#ifndef TST_ASSISTANT_SMOKE_H
#define TST_ASSISTANT_SMOKE_H

#include <QObject>

/*!*********************************************************************************************************************
 * \brief QtTest coverage for AssistantAgent / AssistantChatPanel / MCP wiring.
 *
 * Does not write DOOR QSettings (Assistant input history / Tools) under LIBMAN_TESTING.
 **********************************************************************************************************************/
class AssistantSmokeTest : public QObject
{
    Q_OBJECT

private slots:
    void panelAndAgentSmoke();
    void agentHttpPayloadBranches();
    void mcpHeuristicAndFormat();
    void systemPromptEmLookalikeRules();
    void agentSkillsStoreAndPrompt();
};

#endif // TST_ASSISTANT_SMOKE_H
