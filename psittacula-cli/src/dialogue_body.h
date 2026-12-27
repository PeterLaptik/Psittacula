#ifndef RDIALOGUE_BODY_INCLUDED_H
#define RDIALOGUE_BODY_INCLUDED_H

#include "tool_base.h"
#include <string>
#include <map>
#include <memory>

// Full dialogue session: body + data (model, tools with dispatcher, etc)
// The object is sent as a data for completions POST requests
class DialogueBody
{
    public:
         DialogueBody();

         ~DialogueBody();

        void AddUserMessage(const std::string &message);

        /// Removes the last exchange: trailing user message plus any assistant /
        /// tool messages that followed it (used to roll back after ESC cancel)
        void RemoveLastExchange();

        void AddSystemMessage(const std::string &sys_message);

        bool AddResponse(const std::string &response);

        void AddToolResponses(const std::vector<ToolResponse> &responses);

        void ClearHistory();

        void SetModel(const std::string &model);

        void RegisterTool(ToolBase *tool);

        /// Dump full body to a JSON string
        std::string ToJsonString() const;

        /// Dump a dialogue only to a pure text
        std::string ToPureText() const;

        /// Restore body from JSON string
        void FromJsonString(const std::string &data);

        std::string GetSystemMessage() const;

        /// The inverse of the <available_skills> append AddSystemMessage()
        /// performs: removes the block appended at the tail of the stored
        /// system message and returns the plain rules text. GetSystemMessage()
        /// applies this on return, so callers that compare or display the
        /// rules (the GUI Rules-tree check mark, the TUI's "/rules show") see
        /// exactly the text that was passed into AddSystemMessage() - the
        /// block must never round-trip back into a new AddSystemMessage()
        /// call (it would stack up with every rules re-selection).
        static std::string WithoutSkillsBlock(std::string sys_message);

        void ClearContext();

        /// Returns a new dialogue body for asking LLM to summarize context
        /// The method implementation returns new dialogue body without msg_num last messages
        std::string GetBodyForSummarizing(int msg_num) const;

        // Compress the dialogue with summarized information
        void Compress(std::string summarized_msg, int msg_left);

    private:
        void AddToolCallMessages(const std::vector<ToolResponse> &responses);
        void PurgePreviousFileContents(const std::vector<ToolResponse> &responses);

        std::string m_model = "any";
        
        // PIMPL for RapidJSON document
        struct RequestJson;
        std::unique_ptr<RequestJson> m_request;
};

#endif // RDIALOGUE_BODY_INCLUDED_H
