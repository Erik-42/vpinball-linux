// license:GPLv3+

#pragma once

#include "imgui/imgui.h"

#include <atomic>
#include <chrono>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

class LiveUI;

// In-editor / in-game AI chat panel: sends context (debugger log, table analysis,
// selection) to the local Ollama (or configured) provider and can run VBScript
// replies through the table script interpreter.
//
// The panel is laid out like the chat of a desktop application: a toolbar with
// the actions, the messages as bubbles (user on the right, assistant on the
// left), and a multi-line composer below it (Enter sends, Shift+Enter starts a
// new line).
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

   // Applies the ```json action block of the last assistant reply to the open table
   // (table information, script, parts and table settings). The accepted actions are
   // described by ActionProtocol() and sent with every request, so the model knows them.
   void ApplyLastReplyActions();

   void Update(); // Renders when opened; called every frame from LiveUI::RenderUI()

private:
   struct ChatLine
   {
      enum class Role { System, User, Assistant, Error };
      Role role = Role::User;
      string text;
      string when; // "HH:MM" shown above the bubble, empty for the welcome line
      string meta; // what produced the line: provider, model and duration ("4,2 s · fcc · …")
   };

   void RenderToolbar();
   void RenderChatLine(const ChatLine &line, int id, float dpi, bool pending = false);
   void RenderPendingLine(float dpi);
   void RenderComposer(float dpi);
   void SendCurrentPrompt();
   void RunLastReplyAsScript();
   void CopyLastAssistantReply() const;
   string BuildTableContext() const;
   string BuildSelectionContext() const;
   void AttachTableContextIfMissing();
   void DrainPendingReplies();
   bool AtBottom() const;

   LiveUI &m_liveUI;

   bool m_isOpened = false;
   string m_context; // Attached context shown above the chat
   string m_input;
   std::deque<ChatLine> m_chat;
   std::atomic<bool> m_busy { false };
   std::atomic<bool> m_alive { true };
   bool m_scrollToBottom = true;
   bool m_focusInput = false;

   // Request in progress: the window shows what is waiting, for whom and since when, so a slow
   // model never looks like a click that did nothing.
   std::chrono::steady_clock::time_point m_requestStart;
   bool m_requestPending = false;
   string m_requestProvider = "local"; // provider and model (or "auto") of that request
   string m_requestModel = "auto";
   size_t m_requestChars = 0; // size of what was sent

   mutable std::mutex m_pendingMutex;
   std::vector<ChatLine> m_pending; // Filled by worker threads, drained on UI thread
};
