#include "ScoreManager.h"

#include <fstream>
#include <iostream>
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <limits>

namespace {
    const char kScoreFilePath[] = "scores.bin";
    const char kLegacyScoreFilePath[] = "scores.txt";
    const char kScoreFileMagic[] = "ISCR";
    const std::uint32_t kScoreFileVersion = 1;

    void writeUint32(std::ostream& output, std::uint32_t value) {
        const char bytes[] = {
            static_cast<char>(value & 0xff),
            static_cast<char>((value >> 8) & 0xff),
            static_cast<char>((value >> 16) & 0xff),
            static_cast<char>((value >> 24) & 0xff)
        };
        output.write(bytes, sizeof(bytes));
    }

    bool readUint32(std::istream& input, std::uint32_t& value) {
        unsigned char bytes[4];
        input.read(reinterpret_cast<char*>(bytes), sizeof(bytes));
        if (!input) {
            return false;
        }

        value = static_cast<std::uint32_t>(bytes[0])
            | (static_cast<std::uint32_t>(bytes[1]) << 8)
            | (static_cast<std::uint32_t>(bytes[2]) << 16)
            | (static_cast<std::uint32_t>(bytes[3]) << 24);
        return true;
    }
}

ScoreManager::ScoreManager()
    : m_path(kScoreFilePath)
{
    loadHighScores(m_path);
}

ScoreManager& ScoreManager::instance() {
    static ScoreManager manager;
    return manager;
}

std::string ScoreManager::normalizeInitials(const std::string& input) const {
    std::string out;
    for (size_t i = 0; i < input.size() && out.size() < 3; ++i) {
        const unsigned char ch = static_cast<unsigned char>(input[i]);
        if (std::isalpha(ch)) {
            out.push_back(static_cast<char>(std::toupper(ch)));
        }
    }
    while (out.size() < 3) {
        out.push_back('A');
    }
    return out.substr(0, 3);
}

void ScoreManager::loadHighScores(const std::string& path) {
    m_path = path;
    m_scores.clear();

    std::ifstream input(path.c_str(), std::ios::binary);
    if (!input.is_open()) {
        if (path != kScoreFilePath) {
            return;
        }

        std::ifstream legacyInput(kLegacyScoreFilePath);
        if (!legacyInput.is_open()) {
            return;
        }

        std::string initials;
        int score = 0;
        while (legacyInput >> initials >> score) {
            if (score <= 0) {
                continue;
            }
            ScoreEntry entry;
            entry.initials = normalizeInitials(initials);
            entry.score = score;
            m_scores.push_back(entry);
        }
        std::sort(m_scores.begin(), m_scores.end(),
            [](const ScoreEntry& a, const ScoreEntry& b) {
                return a.score > b.score;
            });
        if (m_scores.size() > 10) {
            m_scores.resize(10);
        }
        saveHighScores(m_path);
        return;
    }

    char magic[sizeof(kScoreFileMagic) - 1];
    std::uint32_t version = 0;
    std::uint32_t count = 0;
    if (!input.read(magic, sizeof(magic))
        || !readUint32(input, version)
        || !readUint32(input, count)
        || !std::equal(magic, magic + sizeof(magic), kScoreFileMagic)
        || version != kScoreFileVersion
        || count > 10) {
        std::cerr << "El archivo de puntajes tiene un formato inválido: "
                  << path << std::endl;
        return;
    }

    for (std::uint32_t i = 0; i < count; ++i) {
        char initials[3];
        std::uint32_t score = 0;
        if (!input.read(initials, sizeof(initials))
            || !readUint32(input, score)
            || score > static_cast<std::uint32_t>(std::numeric_limits<int>::max())) {
            std::cerr << "El archivo de puntajes está incompleto o es inválido: "
                      << path << std::endl;
            m_scores.clear();
            return;
        }

        ScoreEntry entry;
        entry.initials = normalizeInitials(std::string(initials, sizeof(initials)));
        entry.score = static_cast<int>(score);
        m_scores.push_back(entry);
    }

    if (input.peek() != std::char_traits<char>::eof()) {
        std::cerr << "El archivo de puntajes contiene datos adicionales: "
                  << path << std::endl;
        m_scores.clear();
        return;
    }

    std::sort(m_scores.begin(), m_scores.end(),
        [](const ScoreEntry& a, const ScoreEntry& b) {
            return a.score > b.score;
        });
}

void ScoreManager::saveHighScores(const std::string& path) {
    std::ofstream output(path.c_str(), std::ios::binary | std::ios::out | std::ios::trunc);
    if (!output.is_open()) {
        std::cerr << "No se pudo guardar el archivo de puntajes: " << path << std::endl;
        return;
    }

    const std::uint32_t count = static_cast<std::uint32_t>(
        std::min<std::size_t>(m_scores.size(), 10));
    output.write(kScoreFileMagic, sizeof(kScoreFileMagic) - 1);
    writeUint32(output, kScoreFileVersion);
    writeUint32(output, count);
    for (std::uint32_t i = 0; i < count; ++i) {
        const std::string initials = normalizeInitials(m_scores[i].initials);
        output.write(initials.data(), 3);
        writeUint32(output, static_cast<std::uint32_t>(m_scores[i].score));
    }
    if (!output) {
        std::cerr << "No se pudo completar el guardado de puntajes: "
                  << path << std::endl;
    }
}

void ScoreManager::registerScore(int score, const std::string& player) {
    if (score <= 0) {
        return;
    }

    ScoreEntry entry;
    entry.initials = normalizeInitials(player);
    entry.score = score;
    m_scores.push_back(entry);
    std::sort(m_scores.begin(), m_scores.end(),
        [](const ScoreEntry& a, const ScoreEntry& b) {
            return a.score > b.score;
        });
    if (m_scores.size() > 10) {
        m_scores.resize(10);
    }
    saveHighScores(m_path);
}

std::vector<int> ScoreManager::getTopScores() const {
    std::vector<int> top;
    for (size_t i = 0; i < m_scores.size(); ++i) {
        top.push_back(m_scores[i].score);
    }
    return top;
}

std::vector<ScoreManager::ScoreEntry> ScoreManager::getEntries() const {
    return m_scores;
}

int ScoreManager::getBestScore() const {
    if (m_scores.empty()) {
        return 0;
    }
    return m_scores.front().score;
}
