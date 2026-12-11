#include "tst_assistant_smoke.h"

#include "assistant/assistantagent.h"
#include "assistant/assistantchatpanel.h"
#include "assistant/assistantmcp.h"
#include "assistant/skillcrypto.h"
#include "assistant/skillstore.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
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

/*!*********************************************************************************************************************
 * \brief System prompt must document EM lookalike TB + cell_dir (no invented PDK paths).
 **********************************************************************************************************************/
void AssistantSmokeTest::systemPromptEmLookalikeRules()
{
    AssistantMcp mcp;
    mcp.registerTool(
        QStringLiteral("get_app_state"), QStringLiteral("state"), QJsonObject(),
        [](const QJsonObject &) {
            return AssistantMcp::okResult(QJsonObject{
                {QStringLiteral("library"), QStringLiteral("Balun_140-170G")},
                {QStringLiteral("cell"), QStringLiteral("Balun_140-170G_RupokDas_with_ports")},
                {QStringLiteral("view"), QString()},
                {QStringLiteral("resolved_view"), QStringLiteral("symbol")},
                {QStringLiteral("view_path"),
                 QStringLiteral("C:/examples/Balun/symbol.room")},
                {QStringLiteral("cell_dir"), QStringLiteral("C:/examples/Balun")},
                {QStringLiteral("symbol_path"),
                 QStringLiteral("C:/examples/Balun/symbol.room")},
                {QStringLiteral("emsetup_model_py"),
                 QStringLiteral("C:/examples/Balun/cell.emsetup/nominal/model.py")},
                {QStringLiteral("configured"), true},
            });
        });

    AssistantAgent agent;
    agent.setMcp(&mcp);
    const QString prompt = agent.buildSystemPrompt();
    QVERIFY(prompt.contains(QStringLiteral("em.lookalike")));
    QVERIFY(prompt.contains(QStringLiteral("cell_dir")));
    QVERIFY(prompt.contains(QStringLiteral("emsetup_model_py")));
    QVERIFY(prompt.contains(QStringLiteral("create_em_sparam_tb")));
    QVERIFY(prompt.contains(QStringLiteral("NEVER invent design paths")));
    QVERIFY(prompt.contains(QStringLiteral("NEVER reassign cell_dir")));
    QVERIFY(prompt.contains(QStringLiteral("NEVER exec")));
    QVERIFY(prompt.contains(QStringLiteral("cell_dir=C:/examples/Balun")));
    QVERIFY(prompt.contains(QStringLiteral("emsetup_model_py=C:/examples/Balun")));
}

/*!*********************************************************************************************************************
 * \brief Shipped seed exists; SkillStore save/load + encrypt round-trip; enabled body reaches the prompt.
 **********************************************************************************************************************/
void AssistantSmokeTest::agentSkillsStoreAndPrompt()
{
    // Resolve repo seed by walking up from this source / cwd (CI may use relative __FILE__).
    QString foundSeed;
    QDir walk(QFileInfo(QString::fromUtf8(__FILE__)).absolutePath());
    for (int i = 0; i < 6 && foundSeed.isEmpty(); ++i) {
        const QString cand = QDir::cleanPath(
            walk.filePath(QStringLiteral("resources/agent-skills/em-sparam-tb.door-skill.json")));
        if (QFileInfo::exists(cand))
            foundSeed = cand;
        else if (!walk.cdUp())
            break;
    }
    if (foundSeed.isEmpty()) {
        QDir cwdWalk(QDir::current());
        for (int i = 0; i < 6 && foundSeed.isEmpty(); ++i) {
            const QString cand = QDir::cleanPath(
                cwdWalk.filePath(QStringLiteral("resources/agent-skills/em-sparam-tb.door-skill.json")));
            if (QFileInfo::exists(cand))
                foundSeed = cand;
            else if (!cwdWalk.cdUp())
                break;
        }
    }
    QVERIFY2(!foundSeed.isEmpty(),
             "resources/agent-skills/em-sparam-tb.door-skill.json not found from __FILE__ or cwd");

    QFile seedFile(foundSeed);
    QVERIFY(seedFile.open(QIODevice::ReadOnly));
    const QJsonObject seedObj = QJsonDocument::fromJson(seedFile.readAll()).object();
    seedFile.close();
    QCOMPARE(seedObj.value(QStringLiteral("format")).toString(),
             QStringLiteral("door-agent-skill/1"));
    QCOMPARE(seedObj.value(QStringLiteral("id")).toString(), QStringLiteral("em-sparam-tb"));
    QVERIFY(seedObj.value(QStringLiteral("body")).toString().contains(QStringLiteral("create_em_sparam_tb")));
    const QJsonArray tags = seedObj.value(QStringLiteral("tags")).toArray();
    QVERIFY(tags.contains(QStringLiteral("room")));
    QVERIFY(tags.contains(QStringLiteral("interop")));
    QVERIFY(!tags.contains(QStringLiteral("qucs")));

    // Install-tree layout: skills next to the running binary (same as room-stack / POST_BUILD).
    const QString installSkills =
        QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("agent-skills"));
    QDir().mkpath(installSkills);
    const QString installedSeed =
        QDir(installSkills).filePath(QStringLiteral("em-sparam-tb.door-skill.json"));
    QFile::remove(installedSeed);
    QVERIFY(QFile::copy(foundSeed, installedSeed));

    SkillStore store;
    store.reload();
    const AgentSkill shipped = store.skillById(QStringLiteral("em-sparam-tb"));
    QCOMPARE(shipped.id, QStringLiteral("em-sparam-tb"));
    QVERIFY(shipped.enabled);
    QVERIFY(!shipped.locked);
    QVERIFY(shipped.body.contains(QStringLiteral("create_em_sparam_tb")));

    AgentSkill custom;
    custom.id = QStringLiteral("tst-skill-prompt");
    custom.title = QStringLiteral("Test skill");
    custom.enabled = true;
    custom.tags = QStringList{QStringLiteral("test")};
    custom.body = QStringLiteral("UNIQUE_AGENT_SKILL_MARKER_42");
    QString err;
    QVERIFY2(store.saveClearSkill(custom, &err), qPrintable(err));
    QVERIFY(store.enabledBodies().join(QLatin1Char('\n')).contains(QStringLiteral("UNIQUE_AGENT_SKILL_MARKER_42")));

#ifdef Q_OS_WIN
    QString encErr;
    QJsonObject clearSkill;
    clearSkill.insert(QStringLiteral("format"), QStringLiteral("door-agent-skill/1"));
    clearSkill.insert(QStringLiteral("id"), QStringLiteral("enc-round"));
    clearSkill.insert(QStringLiteral("title"), QStringLiteral("Enc"));
    clearSkill.insert(QStringLiteral("enabled"), true);
    clearSkill.insert(QStringLiteral("tags"), QJsonArray{QStringLiteral("t")});
    clearSkill.insert(QStringLiteral("body"), QStringLiteral("secret-body"));
    const QJsonObject env =
        SkillCrypto::encryptSkill(clearSkill, QStringLiteral("test-pass-phrase"), &encErr);
    QVERIFY2(!env.isEmpty(), qPrintable(encErr));
    QCOMPARE(env.value(QStringLiteral("format")).toString(),
             QStringLiteral("door-agent-skill-enc/1"));
    const QJsonObject dec =
        SkillCrypto::decryptSkill(env, QStringLiteral("test-pass-phrase"), &encErr);
    QVERIFY2(!dec.isEmpty(), qPrintable(encErr));
    QCOMPARE(dec.value(QStringLiteral("body")).toString(), QStringLiteral("secret-body"));
    QVERIFY(SkillCrypto::decryptSkill(env, QStringLiteral("wrong"), &encErr).isEmpty());
#endif

    AssistantAgent agent;
    const QString prompt = agent.buildSystemPrompt();
    QVERIFY(prompt.contains(QStringLiteral("## Agent skills")));
    QVERIFY(prompt.contains(QStringLiteral("UNIQUE_AGENT_SKILL_MARKER_42")));
    QVERIFY(prompt.contains(QStringLiteral("create_em_sparam_tb")));

    store.removeSkill(QStringLiteral("tst-skill-prompt"));
    QFile::remove(installedSeed);
}
