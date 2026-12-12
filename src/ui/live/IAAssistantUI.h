// license:GPLv3+

#pragma once

#include "imgui/imgui.h"

#include <atomic>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

class LiveUI;

// In-editor / in-game AI chat panel: sends context (debugger log, table analysis,
// selection) to the local Ollama (or configured) provider and can run VBScript
// replies through the table script interpreter.
class IAAssistantUI final
{
public:
   explicit IAAssistantUI(LiveUI &liveUI);
   ~IAAssistantUI();

   void Open(const string &initialContext = {}, const string &seedPrompt = {});
   void Close();
   bool IsOpened() const { return m_isOpened; }

   // Appends context used by the next user message (debugger log, table dump, …)
   void SetContext(const string &context);
   void AppendContext(const string &chunk);

   void RequestAnalyzeTable();
   void RequestSuggestTable();
   void InjectSelectionContext();
   void InjectTableContext();

   void Update(); // Renders when opened; called every frame from LiveUI::RenderUI()

private:
   struct ChatLine
   {
      enum class Role { System, User, Assistant, Error };
      Role role = Role::User;
      string text;
   };

   void SendCurrentPrompt();
   void RunLastReplyAsScript();
   void CopyLastAssistantReply() const;
   string BuildTableContext() const;
   string BuildSelectionContext() const;
   void DrainPendingReplies();

   LiveUI &m_liveUI;

   bool m_isOpened = false;
   string m_context; // Attached context shown above the chat
   string m_input;
   std::deque<ChatLine> m_chat;
   std::atomic<bool> m_busy { false };
   std::atomic<bool> m_alive { true };

   mutable std::mutex m_pendingMutex;
   std::vector<ChatLine> m_pending; // Filled by worker threads, drained on UI thread
};
