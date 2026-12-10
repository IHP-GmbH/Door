#ifndef TST_ASSISTANT_SMOKE_H
#define TST_ASSISTANT_SMOKE_H

#include <QObject>

/*! Smoke coverage for AssistantAgent / AssistantChatPanel / MCP wiring. */
class AssistantSmokeTest : public QObject
{
    Q_OBJECT

private slots:
    void panelAndAgentSmoke();
};

#endif // TST_ASSISTANT_SMOKE_H
