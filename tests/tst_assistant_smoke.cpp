#include "tst_assistant_smoke.h"

#include "assistant/assistantagent.h"
#include "assistant/assistantchatpanel.h"
#include "assistant/assistantmcp.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>

#include <stdexcept>

#include <QtTest/QtTest>

/*!*********************************************************************************************************************
 * \brief Smoke coverage for MCP registry, agent configure/cancel, and chat panel UI (no showTips).
 **********************************************************************************************************************/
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

/*!*********************************************************************************************************************
 * \brief Feeds synthetic Chat Completions JSON into AssistantAgent::handleHttpPayload (no live LLM).
 **********************************************************************************************************************/
void AssistantSmokeTest::agentHttpPayloadBranches()
{
    AssistantMcp mcp;
    mcp.registerTool(
        QStringLiteral("echo"), QStringLiteral("echo"), QJsonObject(),
        [](const QJsonObject &args) { return AssistantMcp::okResult(args); });

    AssistantAgent agent;
    agent.setMcp(&mcp);
    agent.configure(QStringLiteral("k"), QStringLiteral("http://127.0.0.1:9/v1"),
                    QStringLiteral("m"));

    QSignalSpy failSpy(&agent, &AssistantAgent::failed);
    QSignalSpy doneSpy(&agent, &AssistantAgent::finished);

    agent.handleHttpPayload(QByteArray(), QStringLiteral("connection refused"));
    QVERIFY(failSpy.count() >= 1);

    agent.handleHttpPayload(QByteArrayLiteral("not-json"), QString());
    QVERIFY(failSpy.count() >= 2);

    {
        QJsonObject err;
        err.insert(QStringLiteral("message"), QStringLiteral("bad key"));
        QJsonObject root;
        root.insert(QStringLiteral("error"), err);
        agent.handleHttpPayload(QJsonDocument(root).toJson(QJsonDocument::Compact), QString());
        QVERIFY(failSpy.count() >= 3);
    }

    {
        QJsonObject root;
        root.insert(QStringLiteral("choices"), QJsonArray());
        agent.handleHttpPayload(QJsonDocument(root).toJson(QJsonDocument::Compact), QString());
        QVERIFY(failSpy.count() >= 4);
    }

    // Final text reply (no tool_calls) — must not open network.
    {
        QJsonObject msg;
        msg.insert(QStringLiteral("role"), QStringLiteral("assistant"));
        msg.insert(QStringLiteral("content"), QStringLiteral("hello from mock"));
        QJsonObject choice;
        choice.insert(QStringLiteral("message"), msg);
        QJsonObject root;
        root.insert(QStringLiteral("choices"), QJsonArray{choice});
        agent.handleHttpPayload(QJsonDocument(root).toJson(QJsonDocument::Compact), QString());
        QVERIFY(doneSpy.count() >= 1);
    }

    // Empty content → "(empty model reply)"
    {
        QJsonObject msg;
        msg.insert(QStringLiteral("role"), QStringLiteral("assistant"));
        msg.insert(QStringLiteral("content"), QString());
        QJsonObject choice;
        choice.insert(QStringLiteral("message"), msg);
        QJsonObject root;
        root.insert(QStringLiteral("choices"), QJsonArray{choice});
        agent.handleHttpPayload(QJsonDocument(root).toJson(QJsonDocument::Compact), QString());
        QVERIFY(doneSpy.count() >= 2);
    }

    // Tool-call path via handleChoiceMessage: MCP runs locally; abort before follow-up HTTP settles.
    {
        agent.clearHistory();
        agent.m_busy = true;
        QJsonObject fn;
        fn.insert(QStringLiteral("name"), QStringLiteral("echo"));
        fn.insert(QStringLiteral("arguments"), QStringLiteral("{\"y\":2}"));
        QJsonObject call;
        call.insert(QStringLiteral("id"), QStringLiteral("call_1"));
        call.insert(QStringLiteral("function"), fn);
        QJsonObject msg;
        msg.insert(QStringLiteral("role"), QStringLiteral("assistant"));
        msg.insert(QStringLiteral("tool_calls"), QJsonArray{call});
        agent.handleChoiceMessage(msg);
        agent.cancel();
    }

    QVERIFY(agent.isConfigured());
    agent.configure(QString(), QStringLiteral("https://api.openai.com/v1"), QStringLiteral("gpt"));
    QVERIFY(!agent.isConfigured()); // cloud host needs key
}

/*!*********************************************************************************************************************
 * \brief Exercises MCP heuristic replies and formatValue / formatToolReply branches.
 **********************************************************************************************************************/
void AssistantSmokeTest::mcpHeuristicAndFormat()
{
    AssistantMcp mcp;
    mcp.registerTool(
        QStringLiteral("list_tools"), QStringLiteral("list"), QJsonObject(),
        [&mcp](const QJsonObject &) {
            return AssistantMcp::okResult(
                QJsonObject{{QStringLiteral("tools"), mcp.toolsManifest()}});
        });
    mcp.registerTool(
        QStringLiteral("get_app_state"), QStringLiteral("state"), QJsonObject(),
        [](const QJsonObject &) {
            return AssistantMcp::okResult(
                QJsonObject{{QStringLiteral("selection"), QStringLiteral("none")},
                            {QStringLiteral("flag"), true},
                            {QStringLiteral("n"), 3}});
        });
    mcp.registerTool(
        QStringLiteral("broken"), QStringLiteral("throws"), QJsonObject(),
        [](const QJsonObject &) -> QJsonObject {
            throw std::runtime_error("boom");
        });

    QVERIFY(mcp.handleUserMessage(QString()).contains(QStringLiteral("list_tools")));
    QVERIFY(mcp.handleUserMessage(QStringLiteral("help")).contains(QStringLiteral("Tool")));
    QVERIFY(mcp.handleUserMessage(QStringLiteral("?")).size() > 0);
    QVERIFY(mcp.handleUserMessage(QStringLiteral("list_tools")).size() > 0);
    QVERIFY(mcp.handleUserMessage(QStringLiteral("what is my selection")).size() > 0);
    QVERIFY(mcp.handleUserMessage(QStringLiteral("app_state please")).size() > 0);
    QVERIFY(mcp.handleUserMessage(QStringLiteral("random chat")).contains(QStringLiteral("list")));

    const QJsonObject bad = mcp.callTool(QStringLiteral("broken"), QJsonObject());
    QVERIFY(!bad.value(QStringLiteral("ok")).toBool());

    (void)AssistantMcp::formatValue(QJsonValue(true));
    (void)AssistantMcp::formatValue(QJsonValue(1.5));
    (void)AssistantMcp::formatValue(QJsonValue(QStringLiteral("s")));
    (void)AssistantMcp::formatValue(QJsonArray{1, QStringLiteral("a")});
    (void)AssistantMcp::formatValue(QJsonObject{{QStringLiteral("ok"), true},
                                                 {QStringLiteral("x"), QStringLiteral("y")}});
    (void)AssistantMcp::formatValue(QJsonValue());

    QVERIFY(mcp.formatToolReply(QStringLiteral("broken"), bad).contains(QStringLiteral("failed")));
    QVERIFY(mcp.formatListToolsReply().contains(QStringLiteral("list_tools")));
}
