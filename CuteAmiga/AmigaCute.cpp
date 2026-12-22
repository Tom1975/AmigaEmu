/****************************************************************
**
** Qt tutorial 1
**
****************************************************************/

#include <QApplication>
#include <QCommandLineParser>
#include <QCommandLineOption>
#include <cstring>
#include <cstdio>

#include "MainWindow.h"

int main(int argc, char *argv[])
{
   Q_INIT_RESOURCE(resources);

   // --hide must be known before QApplication is created : the "offscreen" platform
   // plugin opens no window and needs no display server at all.
   bool hide = false;
   for (int i = 1; i < argc; i++)
   {
      if (strcmp(argv[i], "--hide") == 0 || strcmp(argv[i], "-hide") == 0)
         hide = true;
   }
   if (hide && qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
   {
      qputenv("QT_QPA_PLATFORM", "offscreen");
   }

   QApplication app(argc, argv);
   QCoreApplication::setOrganizationName("Amiga");
   QCoreApplication::setApplicationName("Amiga");
   QCoreApplication::setApplicationVersion(QT_VERSION_STR);
   QCommandLineParser parser;
   parser.setApplicationDescription(QCoreApplication::applicationName());
   parser.addHelpOption();
   parser.addVersionOption();

   
   QCommandLineOption df0("df0", "Disk image to insert in df0.", "file");
   QCommandLineOption rom("rom", "Kickstart ROM image (default : 'Kickstart 1.2.rom').", "file", "Kickstart 1.2.rom");
   QCommandLineOption hide_option("hide", "Do not display any window (implies --run).");
   QCommandLineOption run("run", "Start emulation at once, without waiting for the debugger.");
   QCommandLineOption frames("frames", "Quit after <n> emulated frames.", "n");
   QCommandLineOption screenshot("screenshot", "Save the last frame (see --frames) to <file> (png).", "file");
   QCommandLineOption slow_ram("slow-ram", "Slow RAM at $C00000 in KB : 0, 256 or 512 (default 512, like an A500 with the A501 expansion).", "kb", "512");
   QCommandLineOption speed("speed", "Emulation speed in % of a real Amiga, 25 to 1000, or 'max' (no sound).", "percent");
   QCommandLineOption wav("wav", "Record the sound to <file> (WAV, 44.1 kHz, 16 bits, stereo).", "file");
   parser.addOption(speed);
   parser.addOption(wav);
   parser.addOption(df0);
   parser.addOption(rom);
   parser.addOption(hide_option);
   parser.addOption(run);
   parser.addOption(frames);
   parser.addOption(screenshot);
   parser.addOption(slow_ram);
   parser.process(app);

   LaunchOptions options;
   options.hide = parser.isSet(hide_option);
   options.run = parser.isSet(run);
   options.rom_path = parser.value(rom);
   options.df0_path = parser.value(df0);
   options.screenshot_path = parser.value(screenshot);
   if (parser.isSet(frames))
   {
      bool ok = false;
      options.frames = parser.value(frames).toUInt(&ok);
      if (!ok)
      {
         fprintf(stderr, "Invalid --frames value\n");
         return 1;
      }
   }
   {
      bool ok = false;
      options.slow_ram_kb = parser.value(slow_ram).toUInt(&ok);
      if (!ok || (options.slow_ram_kb != 0 && options.slow_ram_kb != 256 && options.slow_ram_kb != 512))
      {
         fprintf(stderr, "Invalid --slow-ram value (0, 256 or 512)\n");
         return 1;
      }
   }
   options.wav_path = parser.value(wav);
   if (parser.isSet(speed))
   {
      bool ok = true;
      const QString value = parser.value(speed);
      options.speed = (value == "max") ? static_cast<int>(SpeedControl::UNLIMITED) : value.toInt(&ok);
      if (!ok || (value != "max" && (options.speed < SpeedControl::SPEED_MIN || options.speed > SpeedControl::SPEED_MAX)))
      {
         fprintf(stderr, "Invalid --speed value (25 to 1000, or max)\n");
         return 1;
      }
   }
   if (!options.screenshot_path.isEmpty() && options.frames == 0)
   {
      fprintf(stderr, "--screenshot needs --frames\n");
      return 1;
   }

   MainWindow mainWin;
   if (!options.hide)
   {
      mainWin.show();
   }
   if (!mainWin.InitEmulation(options))
   {
      return 1;
   }

   // Init what can be initialised

   return app.exec();
}
