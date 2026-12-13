// license:GPLv3+

#include "core/stdafx.h"
#include "TableReportModal.h"

#include "core/I18n.h"

#include "imgui_markdown/imgui_markdown.h"
#include "parts/pintable.h"
#include "ui/live/EditorUI.h"
#include "ui/live/IconsLucide.h"
#include "ui/live/LiveUI.h"

#include <fstream>
#include <sstream>

namespace VPX::EditorUI
{

using namespace I18n;

namespace
{
   // Translated title with a stable ImGui id, so the window keeps its state when the language changes
   std::string Title()
   {
      return TrIcon(ICON_LC_STICKY_NOTE, "Table Report") + "###table_report"s;
   }
}

TableReportModal::TableReportModal(EditorUI &editor)
   : m_editor(editor)
{
}

std::filesystem::path TableReportModal::ReportPath(const std::filesystem::path &tableFilename)
{
   if (tableFilename.empty())
      return {};
   const std::filesystem::path stem = tableFilename.stem();
   if (stem.empty())
      return {};
   return tableFilename.parent_path() / (stem.string() + ".md"s);
}

std::filesystem::path TableReportModal::GetPath() const
{
   return m_editor.m_table != nullptr ? ReportPath(m_editor.m_table->m_filename) : std::filesystem::path {};
}

bool TableReportModal::HasReport() const
{
   const std::filesystem::path path = GetPath();
   if (path.empty())
      return false;
   std::error_code ec;
   return std::filesystem::is_regular_file(path, ec);
}

void TableReportModal::Reload()
{
   m_content.clear();
   m_message.clear();
   if (m_path.empty())
   {
      m_message = Tr("This table has no report yet.");
      return;
   }
   std::ifstream input(m_path, std::ios::binary);
   if (!input)
   {
      m_message = std::string(Tr("Report not found")) + ": " + m_path.string();
      return;
   }
   std::ostringstream content;
   content << input.rdbuf();
   m_content = content.str();
   if (m_content.empty())
      m_message = Tr("The report is empty.");
}

void TableReportModal::Show()
{
   m_path = GetPath();
   Reload();
   m_visible = true;
}

void TableReportModal::Render()
{
   if (!m_visible)
      return;

   const float dpi = m_editor.m_liveUI.GetDPI();
   ImGui::SetNextWindowSize(ImVec2(820.f * dpi, 620.f * dpi), ImGuiCond_FirstUseEver);
   ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_FirstUseEver, ImVec2(0.5f, 0.5f));
   const std::string title = Title();
   if (!ImGui::Begin(title.c_str(), &m_visible))
   {
      ImGui::End();
      return;
   }

   if (ImGui::Button(Tr("Reload")))
      Reload();
   ImGui::SameLine();
   if (ImGui::Button(Tr("Close")))
      m_visible = false;
   ImGui::SameLine();
   if (m_path.empty())
      ImGui::TextDisabled("%s", Tr("(no report)"));
   else
      ImGui::TextDisabled("%s", m_path.string().c_str());
   ImGui::Separator();

   if (!m_message.empty())
      ImGui::TextUnformatted(m_message.c_str());

   if (!m_content.empty())
   {
      ImGui::BeginChild("##report", ImVec2(0.f, 0.f), ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar);
      m_editor.m_liveUI.SetMarkdownStartId(ImGui::GetItemID());
      ImGui::Markdown(m_content.c_str(), m_content.length(), m_editor.m_liveUI.GetMarkdownConfig());
      ImGui::EndChild();
   }

   ImGui::End();
}

}
