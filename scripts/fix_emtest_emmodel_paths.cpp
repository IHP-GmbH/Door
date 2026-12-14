/*! Rewrite EMTest *.emmodel.room absolute Windows paths to relatives (Door#10). */
#include "database.h"
#include "cell.h"
#include "cell_content.h"
#include "em_model_data.h"

#include <iostream>
#include <string>

#ifdef _WIN32
#include <direct.h>
#else
#include <unistd.h>
#endif

namespace {

bool isAbsolutePath(const std::string &p)
{
    if (p.empty()) {
        return false;
    }
    if (p.size() >= 2 && std::isalpha(static_cast<unsigned char>(p[0])) && p[1] == ':') {
        return true;
    }
    return p[0] == '/' || p[0] == '\\';
}

std::string parentDir(const std::string &path)
{
    const auto slash = path.find_last_of("/\\");
    if (slash == std::string::npos) {
        return ".";
    }
    if (slash == 0) {
        return path.substr(0, 1);
    }
    return path.substr(0, slash);
}

std::string fileName(const std::string &path)
{
    const auto slash = path.find_last_of("/\\");
    return slash == std::string::npos ? path : path.substr(slash + 1);
}

std::string joinPath(const std::string &dir, const std::string &name)
{
    if (dir.empty() || dir == ".") {
        return name;
    }
    const char last = dir.back();
    if (last == '/' || last == '\\') {
        return dir + name;
    }
#ifdef _WIN32
    return dir + "\\" + name;
#else
    return dir + "/" + name;
#endif
}

bool fileExists(const std::string &path)
{
#ifdef _WIN32
    return _access(path.c_str(), 0) == 0;
#else
    return access(path.c_str(), F_OK) == 0;
#endif
}

/*! Strip trailing .emmodel.room → cell base name. */
std::string emmodelCellBase(const std::string &emPath)
{
    const std::string name = fileName(emPath);
    const std::string suf = ".emmodel.room";
    if (name.size() > suf.size() && name.compare(name.size() - suf.size(), suf.size(), suf) == 0) {
        return name.substr(0, name.size() - suf.size());
    }
    return name;
}

/*! Best-effort: if absolute path is under emDir, return relative with / separators. */
std::string toRelative(const std::string &emDir, const std::string &raw)
{
    if (raw.empty() || !isAbsolutePath(raw)) {
        return raw;
    }
    std::string abs = raw;
    for (char &c : abs) {
        if (c == '\\') {
            c = '/';
        }
    }
    std::string root = emDir;
    for (char &c : root) {
        if (c == '\\') {
            c = '/';
        }
    }
    // Case-insensitive prefix match on Windows drive paths.
    auto lower = [](std::string s) {
        for (char &c : s) {
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
        return s;
    };
    const std::string absL = lower(abs);
    const std::string rootL = lower(root);
    if (absL.compare(0, rootL.size(), rootL) == 0) {
        std::string rel = abs.substr(root.size());
        while (!rel.empty() && (rel[0] == '/' || rel[0] == '\\')) {
            rel.erase(0, 1);
        }
        return rel;
    }
    // Fall back to basename for files we expect beside the emmodel.
    return fileName(raw);
}

} // namespace

int main(int argc, char **argv)
{
    if (argc < 2) {
        std::cerr << "usage: fix_emtest_emmodel_paths <file.emmodel.room>\n";
        return 2;
    }
    std::string emPath = argv[1];
#ifdef _WIN32
    {
        char full[4096];
        if (_fullpath(full, emPath.c_str(), sizeof(full))) {
            emPath = full;
        }
    }
#else
    {
        char *full = realpath(emPath.c_str(), nullptr);
        if (full) {
            emPath = full;
            free(full);
        }
    }
#endif
    const std::string emDir = parentDir(emPath);
    const std::string base = emmodelCellBase(emPath);
    const std::string siblingS2pName = base + ".s2p";
    const std::string siblingS2pPath = joinPath(emDir, siblingS2pName);
    const std::string siblingLayout = base + ".layout.room";

    room::Database db = room::Database::loadFromFile(emPath);
    bool changed = false;
    for (room::Cell &cell : db.lib().cells()) {
        for (room::CellContent &content : cell.contents()) {
            if (!content.hasEmModelPayload() && content.viewType() != room::ViewType::EmModel) {
                continue;
            }
            room::EmModelViewData model = content.emModel();
            auto setField = [&](std::string &field, const std::string &value) {
                if (field != value) {
                    field = value;
                    changed = true;
                }
            };

            if (fileExists(siblingS2pPath)) {
                setField(model.snpPath, siblingS2pName);
            } else {
                const std::string next = toRelative(emDir, model.snpPath);
                setField(model.snpPath, next);
            }
            if (fileExists(joinPath(emDir, siblingLayout))) {
                setField(model.topology.layoutPath, siblingLayout);
            } else {
                setField(model.topology.layoutPath, toRelative(emDir, model.topology.layoutPath));
            }
            setField(model.emstudioPath, toRelative(emDir, model.emstudioPath));
            setField(model.setup.modelPath, toRelative(emDir, model.setup.modelPath));
            setField(model.setup.substratePath, toRelative(emDir, model.setup.substratePath));
            content.setEmModel(std::move(model));
        }
    }

    if (changed) {
        db.saveToFile(emPath, room::ViewType::EmModel, room::SaveOptions{true, false, true, 1});
        std::cout << "rewrote: " << emPath << "\n";
    } else {
        std::cout << "unchanged: " << emPath << "\n";
    }

    const room::Database check = room::Database::loadFromFile(emPath);
    for (const room::Cell &cell : check.lib().cells()) {
        for (const room::CellContent &content : cell.contents()) {
            if (!content.hasEmModelPayload()) {
                continue;
            }
            const room::EmModelViewData &m = content.emModel();
            std::cout << "snpPath=" << m.snpPath << "\n"
                      << "layoutPath=" << m.topology.layoutPath << "\n"
                      << "modelPath=" << m.setup.modelPath << "\n"
                      << "substratePath=" << m.setup.substratePath << "\n";
            if (isAbsolutePath(m.snpPath) || isAbsolutePath(m.topology.layoutPath)) {
                std::cerr << "error: snp/layout still absolute\n";
                return 1;
            }
            if (!fileExists(joinPath(emDir, m.snpPath))) {
                std::cerr << "error: snp missing at " << joinPath(emDir, m.snpPath) << "\n";
                return 1;
            }
            if (!m.topology.layoutPath.empty()
                && !fileExists(joinPath(emDir, m.topology.layoutPath))) {
                std::cerr << "error: layout missing at " << joinPath(emDir, m.topology.layoutPath)
                          << "\n";
                return 1;
            }
        }
    }
    return 0;
}
