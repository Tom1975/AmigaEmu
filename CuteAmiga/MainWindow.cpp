#include "MainWindow.h"
#include "ui_mainwindow.h"

#include <QDir>
#include <QSettings>
#include <QFile>
#include <QFileDialog>
#include <QInputDialog>
#include <QApplication>
#include <cstdio>

MainWindow::MainWindow(QWidget *parent) :
   QMainWindow(parent),
   debug_(this),
   memory_(this),
   copper_(this),
   exec_(this),
   bitplane_(this),
   disk_debug_(this), 
   speed_percent_(100),
   speed_group_(nullptr),
   custom_speed_action_(nullptr),
   ui(new Ui::MainWindow)
{
   ui->setupUi(this);

   ui->display_->SetDragnDropTarget(this);
   
   emu_handler_ = new AmigaEmulation(ui->display_);

   ui->display_->SetHardwareIO(emu_handler_->GetHardwareIO());

   // Menu connection
   connect(ui->actionReset, &QAction::triggered, emu_handler_, &AmigaEmulation::Reset);
   connect(ui->actionCPU, &QAction::triggered, this, &MainWindow::Break);
   connect(ui->actionMemory, &QAction::triggered, this, &MainWindow::Memory);
   connect(ui->actionCopper, &QAction::triggered, this, &MainWindow::Copper);
   connect(ui->actionExec, &QAction::triggered, this, &MainWindow::Exec);
   connect(ui->actionBitplane, &QAction::triggered, this, &MainWindow::Bitplane);
   connect(ui->actionDisk, &QAction::triggered, this, &MainWindow::DiskDebug);
   connect(ui->actionInsert_disk_df0, &QAction::triggered, this, &MainWindow::InsertDisk);

   CreateSpeedMenu();
   QAction* record = new QAction("Record sound (WAV)...", this);
   record->setCheckable(true);
   ui->menuFile->addAction(record);
   connect(record, &QAction::toggled, this, &MainWindow::RecordSound);

   connect(ui->display_, SIGNAL(Update()),
      this, SLOT(Update()), Qt::QueuedConnection);

   // Create debug window
   debug_.SetEmulator(emu_handler_);
   memory_.SetEmulator(emu_handler_);
   copper_.SetEmulator(emu_handler_);
   exec_.SetEmulator(emu_handler_);
   exec_.SetDebugInterface(&debug_);
   bitplane_.SetEmulator(emu_handler_);
   disk_debug_.SetEmulator(emu_handler_);

   // status bar
   led_on_ = new QPixmap(":/Images/led_on.png");
   led_off_ = new QPixmap(":/Images/led_off.png");
   drive_led_on_ = new QPixmap(":/Images/drive_led_on.png");
   drive_led_off_ = new QPixmap(":/Images/drive_led_off.png");
   iconled_ = new QLabel;
   iconled_->setPixmap(*led_off_);

   statusBar()->addWidget(iconled_);

   for (int i = 0; i < 4; i++)
   {
      icondrive_[i].setText("DFx");
      icondrive_[i].setPixmap(*drive_led_off_);
      statusBar()->addWidget(&icondrive_[i]);
   }

   // Speed percentage
   speed_.setNum(0);
   statusBar()->addWidget(&speed_);

}

MainWindow::~MainWindow()
{
   delete emu_handler_;
   delete ui;
}


/////////////////////////////////////////////////////////////////////////////
// initialisation
/////////////////////////////////////////////////////////////////////////////

bool MainWindow::InitEmulation(const LaunchOptions& options)
{
   options_ = options;

   // Load configuration
   LoadConfig();

   // Speed : command line, then last one used. An unattended run does not depend on the configuration.
   SetSpeed(options_.speed >= 0 ? options_.speed : (options_.hide ? 100 : speed_percent_));
   if (!options_.wav_path.isEmpty())
      emu_handler_->RecordSound(options_.wav_path.toStdString());

   // Disk given on the command line
   if (!options_.df0_path.isEmpty())
   {
      Disk* disk = new Disk(options_.df0_path.toStdString());
      if (disk->IsValid())
      {
         emu_handler_->GetMotherboard()->GetDiskController()->GetDiskDrive(0)->InsertDisk(disk);
         df0_path_ = options_.df0_path;
      }
      else
      {
         fprintf(stderr, "Cannot load disk image : %s\n", options_.df0_path.toStdString().c_str());
         delete disk;
      }
   }

   if (options_.frames > 0)
   {
      ui->display_->SetFrameLimit(options_.frames);
      connect(ui->display_, &Display::FrameLimitReached, this, &MainWindow::OnFrameLimitReached, Qt::QueuedConnection);
   }

   // Memory configuration : must be set before the Kickstart sizes the memory
   emu_handler_->GetMotherboard()->GetBus()->SetSlowRamSize(options_.slow_ram_kb * 1024);

   // Start the emulator thread
   if (!emu_handler_->Start(options_.rom_path.toStdString(), options_.run || options_.hide))
   {
      fprintf(stderr, "Cannot start emulation : check ROM file '%s'\n", options_.rom_path.toStdString().c_str());
      return false;
   }
   return true;
}

void MainWindow::OnFrameLimitReached()
{
   if (!options_.screenshot_path.isEmpty())
   {
      if (!ui->display_->GetLastFrame().save(options_.screenshot_path))
      {
         fprintf(stderr, "Cannot save screenshot : %s\n", options_.screenshot_path.toStdString().c_str());
      }
   }
   printf("Frame limit reached (%u frames)\n", options_.frames);
   QApplication::quit();
}

/////////////////////////////////////////////////////////////////////////////
// Configuration load / save
/////////////////////////////////////////////////////////////////////////////
void MainWindow::SaveConfig()
{
   // Save current config
   QSettings settings(QString("config/config.ini"), QSettings::IniFormat);

   // Breakpoints
   auto pb_handler = emu_handler_->GetBreakpointHandler();
   unsigned int nb_bp = pb_handler->GetBreakpointNumber();
   
   unsigned int nb_breapkoints_saved = 0;
   for (unsigned int i = 0; i < nb_bp; i++)
   {
      IBreakpointItem* bp = pb_handler->GetBreakpoint(i);
      const char* str_def = bp->GetString();
      if (str_def != nullptr)
      {
         QString key = "breakpoints/" + QString::number(i);
         settings.setValue(key, str_def);
         nb_breapkoints_saved++;
      }
   }
   settings.setValue("breakpoints/number", nb_breapkoints_saved);

   settings.setValue("emulation/speed", speed_percent_);

   // Disk status (df0-df3)
   if (df0_path_.length() > 0)
   {
      settings.setValue("disk/df0_path_file", df0_path_);
   }
}

void MainWindow::LoadConfig()
{
   // Save current config
   auto pb_handler = emu_handler_->GetBreakpointHandler();
   QSettings settings(QString("config/config.ini"), QSettings::IniFormat);
   
   speed_percent_ = settings.value("emulation/speed", 100).toInt();

   int nb_breapkoints = settings.value("breakpoints/number", 0).toInt();
   
   // Breakpoints
   for (int i = 0; i < nb_breapkoints; i++)
   {
      QString key = "breakpoints/" + QString::number(i);
      std::string str = settings.value(key, 0).toString().toStdString();

      pb_handler->CreateBreakpoint(str.c_str());
   }
   
   // Disk status (df0-df3)
   Motherboard* mb = emu_handler_->GetMotherboard();
   if (df0_path_.length() > 0)
   {
      df0_path_ = settings.value("disk/df0_path_file", 0).toString();
      Disk* disk = new Disk(df0_path_.toStdString());
      if (disk->IsValid())
      {
         mb->GetDiskController()->GetDiskDrive(0)->InsertDisk(disk);
      }
   }
}

/////////////////////////////////////////////////////////////////////////////
// Action handlers
/////////////////////////////////////////////////////////////////////////////
void MainWindow::closeEvent(QCloseEvent *event)
{
   SaveConfig();
}

void MainWindow::CreateSpeedMenu()
{
   QMenu* menu = new QMenu("Speed", this);
   ui->menubar->insertMenu(ui->menuDebug->menuAction(), menu);
   speed_group_ = new QActionGroup(this);

   for (int percent : { 25, 50, 75, 100, 150, 200, 400, static_cast<int>(SpeedControl::UNLIMITED) })
   {
      QString text = QString::number(percent) + " %";
      if (percent == 100) text += " (real Amiga)";
      if (percent == SpeedControl::UNLIMITED) text = "Maximum (no sound)";
      QAction* action = menu->addAction(text);
      action->setCheckable(true);
      action->setData(percent);
      speed_group_->addAction(action);
      connect(action, &QAction::triggered, this, [this, percent]() { SetSpeed(percent); });
   }
   custom_speed_action_ = menu->addAction("Other...");
   custom_speed_action_->setCheckable(true);
   speed_group_->addAction(custom_speed_action_);
   connect(custom_speed_action_, &QAction::triggered, this, &MainWindow::AskSpeed);
}

void MainWindow::SetSpeed(int percent)
{
   if (percent != SpeedControl::UNLIMITED)
      percent = qBound(static_cast<int>(SpeedControl::SPEED_MIN), percent, static_cast<int>(SpeedControl::SPEED_MAX));
   speed_percent_ = percent;
   emu_handler_->SetSpeed(percent);

   QAction* current = custom_speed_action_;
   for (QAction* action : speed_group_->actions())
   {
      if (action != custom_speed_action_ && action->data().toInt() == percent)
         current = action;
   }
   current->setChecked(true);
}

void MainWindow::AskSpeed()
{
   bool ok = false;
   const int current = (speed_percent_ == SpeedControl::UNLIMITED) ? 100 : speed_percent_;
   const int percent = QInputDialog::getInt(this, "Speed", "Speed, in % of a real Amiga :", current, SpeedControl::SPEED_MIN, SpeedControl::SPEED_MAX, 5, &ok);
   SetSpeed(ok ? percent : speed_percent_);
}

void MainWindow::RecordSound(bool on)
{
   QString path;
   if (on)
   {
      path = QFileDialog::getSaveFileName(this, "Record sound", QString(), "WAV (*.wav)");
      if (path.isEmpty())
      {
         static_cast<QAction*>(sender())->setChecked(false);
         return;
      }
   }
   emu_handler_->RecordSound(path.toStdString());
}

void MainWindow::Break()
{
   emu_handler_->Break();
   debug_.Update();
   debug_.show();
   memory_.Update();
   copper_.Update();
   exec_.Update();
   bitplane_.Update();
   disk_debug_.Update();
}

void MainWindow::Copper ()
{
   copper_.Update();
   copper_.show();
}

void MainWindow::Memory()
{
   memory_.Update();
   memory_.show();
}

void MainWindow::Exec()
{
   exec_.Update();
   exec_.show();
}

void MainWindow::Bitplane()
{
   bitplane_.Update();
   bitplane_.show();
}

void MainWindow::DiskDebug()
{
   disk_debug_.Update();
   disk_debug_.show();
}


void MainWindow::InsertDisk()
{
   // Select file to open
   QString filename = QFileDialog::getOpenFileName(this, "Choose File");

   if (filename.isEmpty())
      return;

   // Open it.
   Motherboard* mb = emu_handler_->GetMotherboard();

   Disk* disk = new Disk (filename.toStdString());
   if (disk->IsValid())
   {
      mb->GetDiskController()->GetDiskDrive(0)->InsertDisk(disk);
      // Update df0 config
      df0_path_ = filename;
   }
   else
   {
      df0_path_ = "";
      delete disk;
   }
}

/////////////////////////////////////////////////////////////////////////////
// Draw & update
/////////////////////////////////////////////////////////////////////////////
void MainWindow::Update()
{
   ui->display_->update();
   
   Motherboard* mb = emu_handler_->GetMotherboard();

   // Main power Led
   // Read CIA-A, PA1
   iconled_->setPixmap(mb->GetLed()?*led_on_ :*led_off_);

   // Disk drive status
   for (int i = 0; i < 4; i++)
   {
      icondrive_[i].setPixmap( mb->GetDriveLed(i)?*drive_led_on_:*drive_led_off_);
   }

   // Speed percentage
   QString text = QString::number(emu_handler_->GetSpeed()) + " %";
   if (speed_percent_ == SpeedControl::UNLIMITED)
      text += " (max)";
   else if (speed_percent_ != 100)
      text += " (" + QString::number(speed_percent_) + " %)";
   speed_.setText(text);
}

/////////////////////////////////////////////////////////////////////////////
// Drag'n'Drop
/////////////////////////////////////////////////////////////////////////////
void MainWindow::OpenFiles(const QStringList& pathList)
{
   for (int i = 0; i < pathList.size() && i < 4; ++i)
   {
      // Load first 4 files ( df0 to df3 )
      Motherboard* mb = emu_handler_->GetMotherboard();
      Disk* disk = new Disk(pathList[i].toStdString(), emu_handler_);
      if (disk->IsValid())
      {
         mb->GetDiskController()->GetDiskDrive(0)->InsertDisk(disk);
         // Update df0 config
         df0_path_ = pathList[i];
      }
      else
      {
         df0_path_ = "";
         delete disk;
      }
   }
}
