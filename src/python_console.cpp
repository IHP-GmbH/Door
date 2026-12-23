#include "python_console.h"
#include "room_python_path.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QStandardPaths>
#include <QTemporaryFile>

namespace {

constexpr const char kDoneSentinel[] = "@@LIBMAN_DONE@@";
constexpr const char kFailSentinel[] = "@@LIBMAN_FAIL@@";
constexpr const char kJsonPrefix[] = "@@LIBMAN_JSON@@";

// Fallback only if python/libman_console.py cannot be found (dev misconfig).
const char kEmbeddedDriverFallback[] = R"PY(
import sys, traceback, json, os
g = {"__name__": "__main__"}
try:
    import room
    g["room"] = room
except Exception as e:
    print("WARNING: import room failed: %s" % e, file=sys.stderr)

def load(path):
    exec(open(path, encoding="utf-8-sig").read(), g)

def _emit(cmd, **payload):
    msg = {"cmd": cmd}
    msg.update(payload)
    sys.stdout.write("@@LIBMAN_JSON@@" + json.dumps(msg, ensure_ascii=False) + "\n")
    sys.stdout.flush()

def define(library, path):
    abs_path = os.path.abspath(os.path.expanduser(str(path)))
    _emit("define", library=str(library), path=abs_path)
    return abs_path

def undefine(library, path):
    abs_path = os.path.abspath(os.path.expanduser(str(path)))
    _emit("undefine", library=str(library), path=abs_path)
    return abs_path

def _lm_call(cmd, **payload):
    _emit(cmd, **payload)
    line = sys.stdin.readline()
    if not line:
        raise RuntimeError("%s: DOOR did not reply" % cmd)
    text = line.rstrip("\r\n")
    if text.startswith("ERROR:"):
        raise RuntimeError(text[6:].strip() or ("%s failed" % cmd))
    if text.startswith("OK:"):
        return text[3:]
    return None

def select(library, cell="", view=""):
    return _lm_call("select", library=str(library), cell=str(cell or ""), view=str(view or ""))

def copy_library(library):
    return _lm_call("copy_library", library=str(library))

def copy_cell(library, cell):
    return _lm_call("copy_cell", library=str(library), cell=str(cell))

def copy_view(library, cell, view):
    return _lm_call("copy_view", library=str(library), cell=str(cell), view=str(view))

def paste_library(library, new_name=""):
    return _lm_call("paste_library", library=str(library), new_name=str(new_name or ""))

def paste_cell(cell, library, replace=False):
    return _lm_call("paste_cell", cell=str(cell), dest_library=str(library), replace=bool(replace))

def paste_view(library, cell, replace=False):
    return _lm_call("paste_view", library=str(library), cell=str(cell), replace=bool(replace))

def delete_library(library, delete_files=True):
    return _lm_call("delete_library", library=str(library), delete_files=bool(delete_files))

def delete_cell(library, cell, delete_files=True):
    return _lm_call("delete_cell", library=str(library), cell=str(cell), delete_files=bool(delete_files))

def delete_view(library, cell, view, delete_files=True):
    return _lm_call("delete_view", library=str(library), cell=str(cell), view=str(view), delete_files=bool(delete_files))

def rename_library(library, new_name):
    return _lm_call("rename_library", library=str(library), new_name=str(new_name))

def rename_cell(library, cell, new_name, update_instances=True):
    return _lm_call("rename_cell", library=str(library), cell=str(cell), new_name=str(new_name), update_instances=bool(update_instances))

def rename_view(library, cell, view, new_name):
    return _lm_call("rename_view", library=str(library), cell=str(cell), view=str(view), new_name=str(new_name))

def create_library(library, path):
    abs_path = os.path.abspath(os.path.expanduser(str(path)))
    return _lm_call("create_library", library=str(library), path=abs_path)

def create_cell(library, cell):
    return _lm_call("create_cell", library=str(library), cell=str(cell))

def create_view(library, cell, view):
    return _lm_call("create_view", library=str(library), cell=str(cell), view=str(view))

def replay(path):
    abs_path = os.path.abspath(os.path.expanduser(str(path)))
    return _lm_call("replay", path=abs_path)

def _lm_names(value):
    if value is None:
        return []
    if isinstance(value, str):
        return [part for part in value.replace(",", " ").split() if part]
    return [str(item) for item in value]

def category_create(library, name):
    return _lm_call("category_create", library=str(library), name=str(name))

def category_set_cells(library, category, cells):
    return _lm_call("category_set_cells", library=str(library), category=str(category), cells=_lm_names(cells))

def category_rename(library, category, new_name):
    return _lm_call("category_rename", library=str(library), category=str(category), new_name=str(new_name))

def category_delete(library, category, delete_files=True):
    return _lm_call("category_delete", library=str(library), category=str(category), delete_files=bool(delete_files))

def hierarchy_walk(library, cell, view="", skip_libraries=None):
    return _lm_call("hierarchy_walk", library=str(library), cell=str(cell), view=str(view or ""), skip_libraries=_lm_names(skip_libraries))

def copy_wizard(mode, library, dest_library, cell="", view="", new_name="", views=None, skip_libraries=None, cell_filter="", view_filter="", update_instances="new_copies_only", replace=False):
    return _lm_call("copy_wizard", mode=str(mode), library=str(library), dest_library=str(dest_library), cell=str(cell or ""), view=str(view or ""), new_name=str(new_name or ""), views=_lm_names(views), skip_libraries=_lm_names(skip_libraries), cell_filter=str(cell_filter or ""), view_filter=str(view_filter or ""), update_instances=str(update_instances or "new_copies_only"), replace=bool(replace))

def change_references(library, from_cell, to_cell):
    return _lm_call("change_references", library=str(library), from_cell=str(from_cell), to_cell=str(to_cell))

def delete_by_view(library, cell_filter="", view_filter="", delete_files=True):
    return _lm_call("delete_by_view", library=str(library), cell_filter=str(cell_filter or ""), view_filter=str(view_filter or ""), delete_files=bool(delete_files))

def get_path():
    _emit("get_path")
    line = sys.stdin.readline()
    if not line:
        raise RuntimeError("get_path: DOOR did not reply")
    path = line.rstrip("\r\n")
    if not path:
        raise RuntimeError("get_path: select a project, cell, or view")
    return path

g["load"] = load
g["define"] = define
g["undefine"] = undefine
g["get_path"] = get_path
g["select"] = select
g["copy_library"] = copy_library
g["copy_cell"] = copy_cell
g["copy_view"] = copy_view
g["paste_library"] = paste_library
g["paste_cell"] = paste_cell
g["paste_view"] = paste_view
g["delete_library"] = delete_library
g["delete_cell"] = delete_cell
g["delete_view"] = delete_view
g["rename_library"] = rename_library
g["rename_cell"] = rename_cell
g["rename_view"] = rename_view
g["create_library"] = create_library
g["create_cell"] = create_cell
g["create_view"] = create_view
g["replay"] = replay
g["category_create"] = category_create
g["category_set_cells"] = category_set_cells
g["category_rename"] = category_rename
g["category_delete"] = category_delete
g["hierarchy_walk"] = hierarchy_walk
g["copy_wizard"] = copy_wizard
g["change_references"] = change_references
g["delete_by_view"] = delete_by_view
sys.stdout.flush(); sys.stderr.flush()
while True:
    header = sys.stdin.readline()
    if not header: break
    header = header.strip()
    if not header: continue
    try: nbytes = int(header)
    except ValueError:
        print("ERROR: bad command header: %r" % (header,), file=sys.stderr)
        print("@@LIBMAN_DONE@@"); sys.stdout.flush(); sys.stderr.flush(); continue
    buf = sys.stdin.read(nbytes)
    if len(buf) < nbytes: break
    src = buf if isinstance(buf, str) else buf.decode("utf-8", "replace")
    if src.startswith("@@COMPLETE@@"):
        expr = src[len("@@COMPLETE@@"):].strip()
        names = []; type_name = ""
        try:
            if expr.isidentifier() and expr in g:
                obj = g[expr]
                type_name = type(obj).__name__
                names = [n for n in dir(obj) if isinstance(n, str) and not n.startswith("_")]
                names.sort()
        except BaseException:
            names = []; type_name = ""
        _emit("completions", receiver=expr, type=type_name, names=names)
        print("@@LIBMAN_DONE@@"); sys.stdout.flush(); sys.stderr.flush(); continue
    try:
        try: code = compile(src, "<libman>", "eval")
        except SyntaxError: code = None
        if code is not None:
            result = eval(code, g, g)
            if result is not None: print(repr(result))
        else:
            exec(compile(src, "<libman>", "exec"), g, g)
    except SystemExit: raise
    except BaseException:
        traceback.print_exc()
        print("@@LIBMAN_FAIL@@")
    print("@@LIBMAN_DONE@@"); sys.stdout.flush(); sys.stderr.flush()
)PY";

QStringList uniqueExistingDirs(const QStringList &candidates)
{
    QStringList out;
    for (const QString &path : candidates) {
        if (path.isEmpty()) {
            continue;
        }
        const QFileInfo fi(path);
        if (!fi.exists() || !fi.isDir()) {
            continue;
        }
        const QString abs = fi.absoluteFilePath();
        if (!out.contains(abs)) {
            out.append(abs);
        }
    }
    return out;
}

} // namespace

PythonConsole::PythonConsole(QObject *parent)
    : QObject(parent)
    , m_process(new QProcess(this))
{
    m_process->setProcessChannelMode(QProcess::MergedChannels);
    connect(m_process, &QProcess::readyRead, this, &PythonConsole::onReadyRead);
    connect(m_process,
            QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this,
            &PythonConsole::onProcessFinished);
}

PythonConsole::~PythonConsole()
{
    stop();
}

bool PythonConsole::isRunning() const
{
    return m_process && m_process->state() != QProcess::NotRunning;
}

bool PythonConsole::isBusy() const
{
    return m_busy;
}

QString PythonConsole::findPythonExecutable() const
{
    for (const char *key : {"DOOR_PYTHON", "LIBMAN_PYTHON"}) {
        const QString fromEnv = qEnvironmentVariable(key).trimmed();
        if (!fromEnv.isEmpty() && QFileInfo::exists(fromEnv)) {
            return QFileInfo(fromEnv).absoluteFilePath();
        }
    }

    const QStringList names = {
        QStringLiteral("python"),
        QStringLiteral("python3"),
#ifdef Q_OS_WIN
        QStringLiteral("python.exe"),
        QStringLiteral("python3.exe"),
#endif
    };
    for (const QString &name : names) {
        const QString found = QStandardPaths::findExecutable(name);
        if (!found.isEmpty()) {
            return found;
        }
    }

#ifdef Q_OS_WIN
    const QStringList winCandidates = {
        QDir::home().filePath(QStringLiteral("AppData/Local/Programs/Python/Python311/python.exe")),
        QDir::home().filePath(QStringLiteral("AppData/Local/Programs/Python/Python312/python.exe")),
        QDir::home().filePath(QStringLiteral("AppData/Local/Programs/Python/Python313/python.exe")),
    };
    for (const QString &path : winCandidates) {
        if (QFileInfo::exists(path)) {
            return QFileInfo(path).absoluteFilePath();
        }
    }
#endif
    return {};
}

QString PythonConsole::findRoomPackageDir() const
{
    return resolveRoomPackageDir();
}

QString PythonConsole::findRoomCLibrary() const
{
    const QString env = qEnvironmentVariable("ROOM_C_DLL").trimmed();
    if (!env.isEmpty() && QFileInfo::exists(env)) {
        return QFileInfo(env).absoluteFilePath();
    }

    const QString appDir = QCoreApplication::applicationDirPath();
    QStringList names;
#ifdef Q_OS_WIN
    names << QStringLiteral("room_c.dll") << QStringLiteral("libroom_c.dll");
#elif defined(Q_OS_MACOS)
    names << QStringLiteral("libroom_c.dylib") << QStringLiteral("room_c.dylib");
#else
    names << QStringLiteral("libroom_c.so") << QStringLiteral("room_c.so");
#endif

    QStringList dirs;
    dirs << appDir << QDir(appDir).filePath(QStringLiteral("python"));
    // Portable Linux: door lives in …/dist-bundle/bin, libs in …/lib, package in …/python/room.
    dirs << QDir(appDir).filePath(QStringLiteral("../lib"));
    dirs << QDir(appDir).filePath(QStringLiteral("../python/room"));
    dirs << QDir(appDir).filePath(QStringLiteral("lib"));
    dirs << QDir(appDir).filePath(QStringLiteral("python/room"));

    // Prefer DLL next to the configured Room package / checkout.
    // pkg is the dir that contains room/__init__.py (…/python); room_c often
    // lives inside the package folder itself (…/python/room/).
    const QString pkg = findRoomPackageDir();
    if (!pkg.isEmpty()) {
        dirs << pkg;
        dirs << QDir(pkg).filePath(QStringLiteral("room"));
        dirs << QDir(pkg).filePath(QStringLiteral("../lib"));
        dirs << QDir(pkg).filePath(QStringLiteral("../build-python/python"));
        dirs << QDir(pkg).filePath(QStringLiteral("../build/python"));
        dirs << QDir(pkg).filePath(QStringLiteral("build-python/python"));
        dirs << QDir(pkg).filePath(QStringLiteral("build/python"));
    }

    QDir walk(appDir);
    for (int i = 0; i < 8; ++i) {
        for (const char *build : {"build-python/python", "build/python"}) {
            const QString leaf = QStringLiteral("Room/") + QString::fromUtf8(build);
            dirs << walk.filePath(leaf);
            dirs << QFileInfo(walk.filePath(QStringLiteral("../") + leaf)).absoluteFilePath();
        }
        dirs << walk.filePath(QStringLiteral(".deps/room-build/python"));
        if (!walk.cdUp()) {
            break;
        }
    }

    for (const QString &dir : uniqueExistingDirs(dirs)) {
        for (const QString &name : names) {
            const QString candidate = QDir(dir).filePath(name);
            if (QFileInfo::exists(candidate)) {
                return QFileInfo(candidate).absoluteFilePath();
            }
        }
    }
    return {};
}

QString PythonConsole::findDriverScript() const
{
    for (const char *key : {"DOOR_CONSOLE_PY", "LIBMAN_CONSOLE_PY"}) {
        const QString env = qEnvironmentVariable(key).trimmed();
        if (!env.isEmpty() && QFileInfo::exists(env)) {
            return QFileInfo(env).absoluteFilePath();
        }
    }

    const QString appDir = QCoreApplication::applicationDirPath();
    const QStringList candidates = {
        QDir(appDir).filePath(QStringLiteral("python/door_console.py")),
        QDir(appDir).filePath(QStringLiteral("python/libman_console.py")),
        QDir(appDir).filePath(QStringLiteral("../python/door_console.py")),
        QDir(appDir).filePath(QStringLiteral("../python/libman_console.py")),
        QDir(appDir).filePath(QStringLiteral("../../python/door_console.py")),
        QDir(appDir).filePath(QStringLiteral("../../python/libman_console.py")),
        QDir(appDir).filePath(QStringLiteral("../../../python/door_console.py")),
        QDir(appDir).filePath(QStringLiteral("../../../python/libman_console.py")),
        // cmake build/ next to source tree
        QDir(appDir).filePath(QStringLiteral("../../Door/python/door_console.py")),
        QDir(appDir).filePath(QStringLiteral("../../Door/python/libman_console.py")),
        QDir(appDir).filePath(QStringLiteral("../../LibMan/python/door_console.py")),
        QDir(appDir).filePath(QStringLiteral("../../LibMan/python/libman_console.py")),
    };
    for (const QString &path : candidates) {
        if (QFileInfo::exists(path)) {
            return QFileInfo(path).absoluteFilePath();
        }
    }
    return {};
}

QString PythonConsole::writeEmbeddedDriverFallback() const
{
    QTemporaryFile file(QDir::temp().filePath(QStringLiteral("libman_py_XXXXXX.py")));
    file.setAutoRemove(false);
    if (!file.open()) {
        return {};
    }
    if (file.write(kEmbeddedDriverFallback) < 0) {
        return {};
    }
    file.flush();
    const QString path = file.fileName();
    file.close();
    return path;
}

void PythonConsole::start()
{
    if (isRunning()) {
        return;
    }

    const QString python = findPythonExecutable();
    if (python.isEmpty()) {
        emit failed(tr("Python interpreter not found. Set DOOR_PYTHON or LIBMAN_PYTHON, or install Python on PATH."));
        return;
    }

    QString driver = findDriverScript();
    if (driver.isEmpty()) {
        driver = writeEmbeddedDriverFallback();
        if (driver.isEmpty()) {
            emit failed(tr("Failed to locate python/door_console.py and could not write fallback."));
            return;
        }
    }

    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    const QString roomPkg = findRoomPackageDir();
    if (!roomPkg.isEmpty()) {
        const QString existing = env.value(QStringLiteral("PYTHONPATH"));
        env.insert(QStringLiteral("PYTHONPATH"),
                   existing.isEmpty() ? roomPkg : (roomPkg + QDir::listSeparator() + existing));
    }
    const QString roomC = findRoomCLibrary();
    if (!roomC.isEmpty()) {
        env.insert(QStringLiteral("ROOM_C_DLL"), roomC);
    }

    m_process->setProcessEnvironment(env);
    m_process->setProgram(python);
    m_process->setArguments({QStringLiteral("-u"), driver});
    m_stdoutBuffer.clear();
    m_lineBuffer.clear();
    m_busy = false;
    m_process->start();

    if (!m_process->waitForStarted(10000)) {
        emit failed(tr("Failed to start Python: %1").arg(m_process->errorString()));
        return;
    }

    QString detail = tr("Python: %1").arg(QDir::toNativeSeparators(python));
    detail += tr("\nDriver: %1").arg(QDir::toNativeSeparators(driver));
    if (!roomPkg.isEmpty()) {
        detail += tr("\nPYTHONPATH: %1").arg(QDir::toNativeSeparators(roomPkg));
    }
    if (!roomC.isEmpty()) {
        detail += tr("\nROOM_C_DLL: %1").arg(QDir::toNativeSeparators(roomC));
    }
    emit started(detail);
}

void PythonConsole::stop()
{
    if (!m_process) {
        return;
    }
    if (m_process->state() != QProcess::NotRunning) {
        m_process->write("0\n");
        m_process->closeWriteChannel();
        if (!m_process->waitForFinished(1500)) {
            m_process->kill();
            m_process->waitForFinished(1000);
        }
    }
    m_busy = false;
}

void PythonConsole::execute(const QString &code)
{
    if (!isRunning()) {
        start();
    }
    if (!isRunning()) {
        m_completionRequest = false;
        emit commandFinished(false);
        return;
    }
    if (m_busy) {
        if (!m_completionRequest) {
            emit output(tr("Python console is busy; wait for the previous command to finish."));
        }
        m_completionRequest = false;
        emit commandFinished(false);
        return;
    }

    QString trimmed = code;
    while (trimmed.endsWith(QLatin1Char('\n')) || trimmed.endsWith(QLatin1Char('\r'))) {
        trimmed.chop(1);
    }
    if (trimmed.trimmed().isEmpty()) {
        m_completionRequest = false;
        emit commandFinished(true);
        return;
    }

    const QByteArray payload = trimmed.toUtf8();
    m_busy = true;
    const QByteArray header = QByteArray::number(payload.size()) + '\n';
    if (m_process->write(header) < 0 || m_process->write(payload) < 0) {
        m_busy = false;
        m_completionRequest = false;
        emit output(tr("Failed to write command to Python process."));
        emit commandFinished(false);
        return;
    }
}

bool PythonConsole::requestCompletions(const QString &expr)
{
    const QString id = expr.trimmed();
    if (id.isEmpty() || m_busy || !isRunning()) {
        return false;
    }
    // Only simple identifiers — never eval arbitrary code for completion.
    for (const QChar ch : id) {
        if (!(ch.isLetterOrNumber() || ch == QLatin1Char('_'))) {
            return false;
        }
    }
    m_completionRequest = true;
    execute(QStringLiteral("@@COMPLETE@@%1").arg(id));
    return m_busy; // true if the request was accepted and is in flight
}

void PythonConsole::replyLine(const QString &line)
{
    if (!m_process || m_process->state() == QProcess::NotRunning) {
        return;
    }
    QByteArray payload = line.toUtf8();
    payload.replace('\n', ' ');
    payload.replace('\r', ' ');
    payload.append('\n');
    m_process->write(payload);
}

void PythonConsole::onReadyRead()
{
    m_stdoutBuffer += m_process->readAll();
    emitPendingOutput();
}

void PythonConsole::handleOutputChunk(const QString &chunk)
{
    m_lineBuffer += chunk;
    int nl = m_lineBuffer.indexOf(QLatin1Char('\n'));
    while (nl >= 0) {
        QString line = m_lineBuffer.left(nl);
        m_lineBuffer.remove(0, nl + 1);
        if (line.endsWith(QLatin1Char('\r'))) {
            line.chop(1);
        }

        if (line.startsWith(QLatin1String(kJsonPrefix))) {
            const QByteArray jsonBytes = line.mid(int(sizeof(kJsonPrefix) - 1)).toUtf8();
            QJsonParseError err;
            const QJsonDocument doc = QJsonDocument::fromJson(jsonBytes, &err);
            if (err.error == QJsonParseError::NoError && doc.isObject()) {
                emit libmanCommand(doc.object());
            } else {
                emit output(tr("Bad DOOR CML command JSON: %1").arg(err.errorString()));
            }
        } else if (line == QLatin1String(kFailSentinel)) {
            // Failure is reported through commandFinished(false).
        } else if (!line.isEmpty()) {
            emit output(line + QLatin1Char('\n'));
        }

        nl = m_lineBuffer.indexOf(QLatin1Char('\n'));
    }
}

void PythonConsole::emitPendingOutput()
{
    while (true) {
        const int idx = m_stdoutBuffer.indexOf(kDoneSentinel);
        if (idx < 0) {
            const int lastNl = m_stdoutBuffer.lastIndexOf('\n');
            if (lastNl < 0) {
                return;
            }
            const QByteArray chunk = m_stdoutBuffer.left(lastNl + 1);
            m_stdoutBuffer.remove(0, lastNl + 1);
            handleOutputChunk(QString::fromUtf8(chunk));
            return;
        }

        const QByteArray before = m_stdoutBuffer.left(idx);
        m_stdoutBuffer.remove(0, idx + int(sizeof(kDoneSentinel) - 1));
        if (m_stdoutBuffer.startsWith('\r')) {
            m_stdoutBuffer.remove(0, 1);
        }
        if (m_stdoutBuffer.startsWith('\n')) {
            m_stdoutBuffer.remove(0, 1);
        }

        const bool failed = QString::fromUtf8(before).contains(QLatin1String(kFailSentinel))
            || m_lineBuffer.contains(QLatin1String(kFailSentinel));
        handleOutputChunk(QString::fromUtf8(before));
        // Flush any incomplete non-JSON line left in m_lineBuffer before finishing.
        if (!m_lineBuffer.isEmpty()) {
            handleOutputChunk(QStringLiteral("\n"));
        }
        m_busy = false;
        m_completionRequest = false;
        emit commandFinished(!failed);
    }
}

void PythonConsole::onProcessFinished(int exitCode, QProcess::ExitStatus status)
{
    emitPendingOutput();
    if (!m_stdoutBuffer.isEmpty()) {
        handleOutputChunk(QString::fromUtf8(m_stdoutBuffer));
        m_stdoutBuffer.clear();
    }
    if (!m_lineBuffer.isEmpty()) {
        emit output(m_lineBuffer);
        m_lineBuffer.clear();
    }
    m_busy = false;
    if (status != QProcess::NormalExit || exitCode != 0) {
        emit failed(tr("Python console exited (code %1).").arg(exitCode));
    }
    emit commandFinished(false);
}
