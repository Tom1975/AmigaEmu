#pragma once 

#include <QMainWindow>
#include <QLabel>
#include <QActionGroup>
#include "DebugDialog.h"
#include "MemoryDialog.h"
#include "CopperDialog.h"
#include "ExecDialog.h"
#include "BitplaneDialog.h"
#include "DiskDialog.h"
#include "AmigaEmulation.h"
#include "IDragNDropTarget.h"

namespace Ui {
class MainWindow;
}

// Command line options
struct LaunchOptions
{
   bool hide = false;              // No window : run unattended
   bool run = false;               // Start emulation at once (forced with hide)
   QString rom_path = "Kickstart 1.2.rom";
   QString df0_path;               // Disk to insert in df0
   unsigned int frames = 0;        // Quit after this number of frames (0 : never)
   QString screenshot_path;        // Save the last frame here when quitting on frame limit
   int speed = -1;                 // Speed in %, 0 : as fast as possible, -1 : last one used (100 % with hide)
   QString wav_path;               // Record the sound to this file
   unsigned int slow_ram_kb = 512; // Slow RAM at $C00000 (A501 trapdoor expansion), 0 to 512 KB
};

class MainWindow : public QMainWindow, public IDragNDropTarget
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = 0);
    ~MainWindow();

    virtual void OpenFiles(const QStringList& pathList);
    virtual void closeEvent(QCloseEvent *event);
    bool InitEmulation(const LaunchOptions& options = LaunchOptions());
    void Break();
    void Memory();
    void Copper();
    void Exec();
    void Bitplane();
    void DiskDebug();
    void SaveConfig();
    void LoadConfig();

    void InsertDisk();

    // Emulation speed in % (0 : as fast as possible)
    void SetSpeed(int percent);
    void AskSpeed();
    void RecordSound(bool on);

public slots:
   void Update();
   void OnFrameLimitReached();

protected:
   // Menu action
   

private:
    Ui::MainWindow *ui;
    AmigaEmulation* emu_handler_;;

    DebugDialog debug_;
    MemoryDialog memory_;
    CopperDialog copper_;
    ExecDialog exec_;
    BitplaneDialog bitplane_;
    DiskDialog disk_debug_;

    // Configuration
    QString df0_path_;
    LaunchOptions options_;

    // Ressources
    QPixmap* led_on_;
    QPixmap* led_off_;
    QPixmap* drive_led_on_;
    QPixmap* drive_led_off_;


    QLabel* iconled_;

    QLabel icondrive_[4];
    QLabel speed_;

    // Speed menu
    void CreateSpeedMenu();
    int speed_percent_;
    QActionGroup* speed_group_;
    QAction* custom_speed_action_;
};

