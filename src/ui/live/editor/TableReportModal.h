// license:GPLv3+

#pragma once

#include <filesystem>
#include <string>

namespace VPX::EditorUI
{

class EditorUI;

// Shows the markdown report the IA Assistant plugin writes next to the analysed table
// ("<table name>.md"), when it exists. The report is only read: regenerate it from the
// IA Assistant menu (Tools > IA Assistant > Analyser la table).
class TableReportModal
{
public:
   explicit TableReportModal(EditorUI &editor);

   // Report file of a table: "<table name>.md" in the folder of the table file
   // (inside the pack folder for tables stored in a .vpz pack)
   static std::filesystem::path ReportPath(const std::filesystem::path &tableFilename);

   // True when the current table has a report on disk (used to enable the menu entry)
   bool HasReport() const;
   std::filesystem::path GetPath() const;

   void Show();
   void Close() { m_visible = false; }
   bool IsVisible() const { return m_visible; }

   void Render();

private:
   void Reload();

   EditorUI &m_editor;
   bool m_visible = false;
   std::filesystem::path m_path;
   std::string m_content;
   std::string m_message;
};

}
