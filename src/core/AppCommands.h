// license:GPLv3+

#pragma once


class AppCommand
{
public:
   virtual ~AppCommand() = default;
   virtual void Execute() = 0;
   virtual int GetExitCode() const { return 0; } // Process exit code, once executed
};

class ShowInfoAndExitCommand : public AppCommand
{
public:
   ShowInfoAndExitCommand(const string& title, const string& message, int exitCode);
   ~ShowInfoAndExitCommand() override = default;
   void Execute() override;

private:
   const string m_title;
   const string m_message;
   const int m_exitCode;
};

class TableBasedCommand : public AppCommand
{
public:
   void SetTableIniFileName(const std::filesystem::path& tableIniFileName) { m_tableIniFileName = tableIniFileName; }

protected:
   explicit TableBasedCommand(const std::filesystem::path& tableFilename);
   // metadataOnly stops the loader after the table definition, for commands that only report
   // what the table declares about itself ('-TableInfo')
   CComObject<PinTable>* LoadTable(bool metadataOnly = false);

   // Result of the last LoadTable(): S_OK, or the error the loader reported. A
   // damaged container still yields a table, but an empty one.
   HRESULT m_loadResult = S_OK;
   std::filesystem::path m_tableIniFileName;
   const std::filesystem::path m_tableFilename;
};

class ExportVBSCommand : public TableBasedCommand
{
public:
   explicit ExportVBSCommand(const std::filesystem::path& tableFilename);
   ~ExportVBSCommand() override = default;
   void Execute() override;
};

class ExportPOVCommand : public TableBasedCommand
{
public:
   explicit ExportPOVCommand(const std::filesystem::path& tableFilename);
   ~ExportPOVCommand() override = default;
   void Execute() override;
};

class PlayTableCommand : public TableBasedCommand
{
public:
   explicit PlayTableCommand(const std::filesystem::path& tableFilename);
   ~PlayTableCommand() override = default;
   void Execute() override;
   int GetExitCode() const override { return m_exitCode; }

   // Native measurement support: end the session after a number of rendered frames instead of asking
   // the table script to add a timer that calls QuitPlayer, and dump the frame timings as JSON
   void SetRunFrames(const int frames) { m_runFrames = frames; }
   void SetExitWhenDone(const bool exitWhenDone) { m_exitWhenDone = exitWhenDone; }
   void SetMetricsFileName(const std::filesystem::path& metricsFileName) { m_metricsFileName = metricsFileName; }

private:
   int m_runFrames = 0; // 0: play until the table (or the user) ends it
   bool m_exitWhenDone = false; // '-exit': no pause menu, close the application once the session ends
   std::filesystem::path m_metricsFileName; // '-DumpMetrics': empty disables the JSON dump
   int m_exitCode = 0; // 1 when the table could not be read
};

class AuditTableCommand : public TableBasedCommand
{
public:
   explicit AuditTableCommand(const std::filesystem::path& tableFilename);
   ~AuditTableCommand() override = default;
   void Execute() override;
   int GetExitCode() const override { return m_exitCode; }

   // '-AuditJson': write the audit as JSON to the given file, or to the standard output when empty
   void SetJsonOutput(const std::filesystem::path& jsonFileName)
   {
      m_json = true;
      m_jsonFileName = jsonFileName;
   }

private:
   bool m_json = false;
   std::filesystem::path m_jsonFileName; // empty: standard output
   int m_exitCode = 0; // 1 when the audit reported errors
};

class TableInfoCommand : public TableBasedCommand
{
public:
   explicit TableInfoCommand(const std::filesystem::path& tableFilename);
   ~TableInfoCommand() override = default;
   void Execute() override;
   int GetExitCode() const override { return m_exitCode; }

   // '-TableInfo': write the table information (the metadata shown by the in-game F12 dialog and the
   // paths related to the table) as JSON to the given file, or to the standard output when empty
   void SetJsonOutput(const std::filesystem::path& jsonFileName) { m_jsonFileName = jsonFileName; }

private:
   std::filesystem::path m_jsonFileName; // empty: standard output
   int m_exitCode = 0; // 2 when the JSON file could not be written
};

class PovEditCommand : public TableBasedCommand
{
public:
   explicit PovEditCommand(const std::filesystem::path& tableFilename);
   ~PovEditCommand() override = default;
   void Execute() override;
};

#ifdef VPX_ENABLE_WIN32_EDITOR
class Win32EditCommand : public TableBasedCommand
{
public:
   Win32EditCommand();
   explicit Win32EditCommand(const std::filesystem::path& tableFilename);
   ~Win32EditCommand() override = default;
   void Execute() override;
   int GetExitCode() const override { return m_exitCode; }

   // Legacy behavior, somewhat hacky/buggy as they rely on global options to get expected behavior
   bool m_minimized = false; // Run the editor minimized, usually in conjunction with the global option to select table on start
   bool m_disablePauseMenu = false; // Disable the pause menu in the editor, leading to escape key to exit

private:
   int m_exitCode = 0;
};
#endif

class LiveEditCommand : public TableBasedCommand
{
public:
   LiveEditCommand();
   explicit LiveEditCommand(const std::filesystem::path& tableFilename);
   ~LiveEditCommand() override = default;
   void Execute() override;
};

class CaptureAttractCommand : public TableBasedCommand
{
public:
   CaptureAttractCommand(const std::filesystem::path& tableFilename, int nFrames, int framesPerSecond, bool cutToLoop);
   ~CaptureAttractCommand() override = default;
   void Execute() override;

private:
   int m_nFrames = 0; // Number of frames to capture for attract mode capture, 0 = disabled
   int m_framesPerSecond = 0;
   bool m_cutToLoop = true;
};

class ValidateTournamentCommand : public TableBasedCommand
{
public:
   ValidateTournamentCommand(const std::filesystem::path& tableFilename, const std::filesystem::path& tournamentFilename);
   ~ValidateTournamentCommand() override = default;
   void Execute() override;

   const std::filesystem::path m_tournamentFilename;
};

class ConvertTableCommand : public TableBasedCommand
{
public:
   ConvertTableCommand(const std::filesystem::path& tableFilename, const std::filesystem::path& targetFilename);
   ~ConvertTableCommand() override = default;
   void Execute() override;
   int GetExitCode() const override { return m_exitCode; }

private:
   const std::filesystem::path m_targetFilename;
   int m_exitCode = 0;
};


class CommandLineProcessor
{
public:
   CommandLineProcessor() = default;

   // Apply command line parameters to the app, and prepare the command to execute (if any)
   void ProcessCommandLine();
   void ProcessCommandLine(int nArgs, const char* szArglist[]);

   std::unique_ptr<AppCommand> m_command;

private:
#ifndef __STANDALONE__
   static const char** CommandLineToArgvA(const char* const CmdLine, int* const _argc);
#endif
   static std::filesystem::path GetPathFromArg(const string& arg);
   static string GetCommandLineHelp();
   static void OnCommandLineError(const string& title, const string& message);
};
