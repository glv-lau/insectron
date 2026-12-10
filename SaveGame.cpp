#include "SaveGame.h"

#include <algorithm>
#include <cerrno>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <map>
#include <sstream>

namespace {
    const char* const kSaveFile = "partida_guardada.bin";
    const char* const kLegacySaveFiles[] = {
        "partida_guardada.txt",
        "savegame.txt"
    };
    const char kSaveFileMagic[] = "ISAV";
    const std::uint32_t kSaveFileVersion = 1;

    static_assert(sizeof(float) == sizeof(std::uint32_t),
                  "El guardado binario requiere float de 32 bits.");
    static_assert(std::numeric_limits<float>::is_iec559,
                  "El guardado binario requiere float IEEE 754.");

    void writeUint32(std::ostream& output, std::uint32_t value) {
        const unsigned char bytes[] = {
            static_cast<unsigned char>(value & 0xff),
            static_cast<unsigned char>((value >> 8) & 0xff),
            static_cast<unsigned char>((value >> 16) & 0xff),
            static_cast<unsigned char>((value >> 24) & 0xff)
        };
        output.write(reinterpret_cast<const char*>(bytes), sizeof(bytes));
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

    void writeFloat(std::ostream& output, float value) {
        std::uint32_t bits = 0;
        std::memcpy(&bits, &value, sizeof(bits));
        writeUint32(output, bits);
    }

    bool readFloat(std::istream& input, float& value) {
        std::uint32_t bits = 0;
        if (!readUint32(input, bits)) {
            return false;
        }
        std::memcpy(&value, &bits, sizeof(value));
        return true;
    }

    bool parseInteger(const std::string& value, int& result) {
        std::istringstream input(value);
        char trailing = '\0';
        return (input >> result) && !(input >> trailing);
    }

    bool parseFloat(const std::string& value, float& result) {
        std::istringstream input(value);
        char trailing = '\0';
        return (input >> result) && !(input >> trailing) && std::isfinite(result);
    }

    bool validState(const SavedGame& state) {
        return state.initials.size() == 3
            && state.score >= 0
            && state.level >= 1
            && state.wave >= 0
            && state.lives >= 1
            && state.lives <= 100
            && std::isfinite(state.playerPosition.x)
            && std::isfinite(state.playerPosition.y);
    }

    sf::Vector2f clampPosition(const sf::Vector2f& position,
                               float screenWidth, float screenHeight) {
        const float maxX = std::max(20.f, screenWidth - 20.f);
        const float maxY = std::max(20.f, screenHeight - 20.f);
        return sf::Vector2f(std::max(20.f, std::min(maxX, position.x)),
                            std::max(20.f, std::min(maxY, position.y)));
    }

    bool readKeyValue(std::istream& input, SavedGame& state,
                      float screenWidth, float screenHeight) {
        std::map<std::string, std::string> values;
        std::string line;
        while (std::getline(input, line)) {
            if (line.empty()) {
                continue;
            }
            const std::string::size_type separator = line.find('=');
            if (separator == std::string::npos
                || !values.insert(std::make_pair(line.substr(0, separator),
                                                 line.substr(separator + 1))).second) {
                return false;
            }
        }

        int score = 0;
        int level = 0;
        int wave = 0;
        int lives = 0;
        std::map<std::string, std::string>::const_iterator initials = values.find("initials");
        std::map<std::string, std::string>::const_iterator scoreValue = values.find("score");
        std::map<std::string, std::string>::const_iterator levelValue = values.find("level");
        std::map<std::string, std::string>::const_iterator waveValue = values.find("wave");
        std::map<std::string, std::string>::const_iterator livesValue = values.find("lives");
        if (initials == values.end() || scoreValue == values.end()
            || levelValue == values.end() || waveValue == values.end()
            || livesValue == values.end()
            || !parseInteger(scoreValue->second, score)
            || !parseInteger(levelValue->second, level)
            || !parseInteger(waveValue->second, wave)
            || !parseInteger(livesValue->second, lives)) {
            return false;
        }

        sf::Vector2f position(screenWidth * 0.5f, screenHeight * 0.86f);
        std::map<std::string, std::string>::const_iterator xValue = values.find("x");
        std::map<std::string, std::string>::const_iterator yValue = values.find("y");
        if ((xValue == values.end()) != (yValue == values.end())
            || (xValue != values.end()
                && (!parseFloat(xValue->second, position.x)
                    || !parseFloat(yValue->second, position.y)))) {
            return false;
        }

        SavedGame loaded;
        loaded.initials = initials->second;
        loaded.score = score;
        loaded.level = level;
        loaded.wave = wave;
        loaded.lives = lives;
        loaded.playerPosition = clampPosition(position, screenWidth, screenHeight);
        if (!validState(loaded)) {
            return false;
        }
        state = loaded;
        return true;
    }

    bool readLegacy(std::istream& input, SavedGame& state,
                    float screenWidth, float screenHeight) {
        SavedGame loaded;
        if (!(input >> loaded.initials >> loaded.score >> loaded.level
                    >> loaded.wave >> loaded.lives)) {
            return false;
        }

        loaded.playerPosition = sf::Vector2f(screenWidth * 0.5f, screenHeight * 0.86f);
        std::string x;
        std::string y;
        if (input >> x) {
            if (!(input >> y) || !parseFloat(x, loaded.playerPosition.x)
                || !parseFloat(y, loaded.playerPosition.y)) {
                return false;
            }
        }

        std::string trailing;
        if (input >> trailing || !validState(loaded)) {
            return false;
        }
        loaded.playerPosition = clampPosition(loaded.playerPosition, screenWidth, screenHeight);
        state = loaded;
        return true;
    }

    bool readFile(std::istream& input, SavedGame& state,
                  float screenWidth, float screenHeight) {
        input >> std::ws;
        const int first = input.peek();
        if (first == std::char_traits<char>::eof()) {
            return false;
        }
        if (std::isalpha(static_cast<unsigned char>(first))) {
            std::string line;
            std::getline(input, line);
            if (line.find('=') == std::string::npos) {
                input.clear();
                input.seekg(0);
                return readLegacy(input, state, screenWidth, screenHeight);
            }
            input.clear();
            input.seekg(0);
        }
        return readKeyValue(input, state, screenWidth, screenHeight);
    }

    bool readBinary(std::istream& input, SavedGame& state,
                    float screenWidth, float screenHeight) {
        char magic[sizeof(kSaveFileMagic) - 1];
        std::uint32_t version = 0;
        char initials[3];
        std::uint32_t score = 0;
        std::uint32_t level = 0;
        std::uint32_t wave = 0;
        std::uint32_t lives = 0;
        float x = 0.f;
        float y = 0.f;
        if (!input.read(magic, sizeof(magic))
            || !readUint32(input, version)
            || !input.read(initials, sizeof(initials))
            || !readUint32(input, score)
            || !readUint32(input, level)
            || !readUint32(input, wave)
            || !readUint32(input, lives)
            || !readFloat(input, x)
            || !readFloat(input, y)
            || !std::equal(magic, magic + sizeof(magic), kSaveFileMagic)
            || version != kSaveFileVersion
            || score > static_cast<std::uint32_t>(std::numeric_limits<int>::max())
            || level > static_cast<std::uint32_t>(std::numeric_limits<int>::max())
            || wave > static_cast<std::uint32_t>(std::numeric_limits<int>::max())
            || lives > static_cast<std::uint32_t>(std::numeric_limits<int>::max())
            || input.peek() != std::char_traits<char>::eof()) {
            return false;
        }

        SavedGame loaded;
        loaded.initials.assign(initials, sizeof(initials));
        loaded.score = static_cast<int>(score);
        loaded.level = static_cast<int>(level);
        loaded.wave = static_cast<int>(wave);
        loaded.lives = static_cast<int>(lives);
        loaded.playerPosition = sf::Vector2f(x, y);
        if (!validState(loaded)) {
            return false;
        }

        loaded.playerPosition = clampPosition(
            loaded.playerPosition, screenWidth, screenHeight);
        state = loaded;
        return true;
    }
}

bool SaveGameStore::load(SavedGame& state, float screenWidth, float screenHeight) {
    if (!std::isfinite(screenWidth) || !std::isfinite(screenHeight)
        || screenWidth < 40.f || screenHeight < 40.f) {
        std::cerr << "No se pudo cargar la partida: dimensiones de pantalla inválidas.\n";
        return false;
    }

    std::ifstream input(kSaveFile, std::ios::binary);
    if (input.is_open()) {
        if (!readBinary(input, state, screenWidth, screenHeight)) {
            std::cerr << "El archivo binario de partida está dañado o es incompatible.\n";
            return false;
        }
        return true;
    }

    for (std::size_t i = 0;
         i < sizeof(kLegacySaveFiles) / sizeof(kLegacySaveFiles[0]); ++i) {
        std::ifstream legacyInput(kLegacySaveFiles[i]);
        if (!legacyInput.is_open()) {
            continue;
        }
        if (!readFile(legacyInput, state, screenWidth, screenHeight)) {
            std::cerr << "El archivo de partida antiguo está dañado o contiene valores inválidos.\n";
            return false;
        }
        return save(state, screenWidth, screenHeight);
    }
    return false;
}

bool SaveGameStore::save(const SavedGame& state, float screenWidth, float screenHeight) {
    if (!std::isfinite(screenWidth) || !std::isfinite(screenHeight)
        || screenWidth < 40.f || screenHeight < 40.f || !validState(state)) {
        std::cerr << "No se pudo guardar la partida: estado inválido.\n";
        return false;
    }

    std::ofstream output(kSaveFile, std::ios::binary | std::ios::out | std::ios::trunc);
    if (!output.is_open()) {
        std::cerr << "No se pudo abrir el archivo de partida para escritura.\n";
        return false;
    }

    const sf::Vector2f position = clampPosition(state.playerPosition, screenWidth, screenHeight);
    output.write(kSaveFileMagic, sizeof(kSaveFileMagic) - 1);
    writeUint32(output, kSaveFileVersion);
    output.write(state.initials.data(), 3);
    writeUint32(output, static_cast<std::uint32_t>(state.score));
    writeUint32(output, static_cast<std::uint32_t>(state.level));
    writeUint32(output, static_cast<std::uint32_t>(state.wave));
    writeUint32(output, static_cast<std::uint32_t>(state.lives));
    writeFloat(output, position.x);
    writeFloat(output, position.y);
    output.close();
    if (!output) {
        std::cerr << "No se pudo escribir el archivo de partida.\n";
        return false;
    }
    return true;
}

bool SaveGameStore::clear() {
    bool success = true;
    const char* const files[] = {
        kSaveFile,
        kLegacySaveFiles[0],
        kLegacySaveFiles[1]
    };
    for (std::size_t i = 0; i < sizeof(files) / sizeof(files[0]); ++i) {
        errno = 0;
        if (std::remove(files[i]) != 0 && errno != ENOENT) {
            std::cerr << "No se pudo eliminar el archivo de partida: "
                      << files[i] << '\n';
            success = false;
        }
    }
    return success;
}
