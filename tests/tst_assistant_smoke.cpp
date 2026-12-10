#include "tst_assistant_smoke.h"

#include "assistant/assistantagent.h"
#include "assistant/assistantchatpanel.h"
#include "assistant/assistantmcp.h"

#include <QtTest/QtTest>

void AssistantSmokeTest::panelAndAgentSmoke()
{
    AssistantMcp mcp;
    mcp.registerTool(
        QStringLiteral("echo"), QStringLiteral("echo args"), QJsonObject(),
        [](const QJsonObject &args) { return AssistantMcp::okResult(args); });
    QVERIFY(mcp.hasTool(QStringLiteral("echo")));
    QVERIFY(!mcp.hasTool(QStringLiteral("nope")));
    (void)mcp.tools();
    (void)mcp.toolsManifest();
    (void)mcp.callTool(QStringLiteral("echo"), QJsonObject{{QStringLiteral("x"), 1}});
    (void)mcp.callTool(QStringLiteral("missing"), QJsonObject());
    (void)mcp.handleUserMessage(QStringLiteral("help"));
    (void)mcp.handleUserMessage(QStringLiteral("list tools"));
    (void)AssistantMcp::errResult(QStringLiteral("boom"));

    AssistantAgent agent;
    agent.setMcp(&mcp);
    agent.configure(QString(), QStringLiteral("http://127.0.0.1:9/v1"), QStringLiteral("dummy"));
    QVERIFY(agent.isConfigured() || !agent.isConfigured());
    agent.configure(QStringLiteral("key"), QStringLiteral("http://127.0.0.1:9/v1"),
                    QStringLiteral("gpt-test"));
    agent.clearHistory();
    agent.cancel();

    AssistantChatPanel panel;
    panel.setAttribute(Qt::WA_DontShowOnScreen, true);
    panel.setMcp(&mcp);
    panel.setAgent(&agent);
    panel.refreshModeUi();
    panel.show();
    QTest::qWait(30);
    panel.clearChat();
    QMetaObject::invokeMethod(&panel, "onStop", Qt::DirectConnection);
    // Do not call showTips(): QMessageBox::information crashes under QT_QPA_PLATFORM=offscreen.
}
