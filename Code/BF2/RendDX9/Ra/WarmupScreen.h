// [CHOSEN, not recovered] What the player sees while the shaders are built before a level: the loading screen with a text and a bar of its own.
// It lives as long as the warm-up (EffectManager::warmShaderCache). Between two effects, update() lets the engine do what it does at each step
// of a level load: it reads the window messages, so the game can be closed, serves the host's own game and paints the loading screen.
// Without a loading screen (LoadStat has no callback) it does nothing.
#ifndef BF2_RENDDX9_RA_WARMUPSCREEN_H
#define BF2_RENDDX9_RA_WARMUPSCREEN_H

#include "../../Core/LoadStat.h"

#include <chrono>
#include <cstdio>
#include <string>

namespace dice {
namespace hfe {
namespace dx9rend {

class WarmupScreen
{
public:
    explicit WarmupScreen(unsigned int total)
        : m_total(total ? total : 1u), m_file(loadStat->m_string0C), m_phase(loadStat->m_string10), m_counter(loadStat->m_loadCounter),
          m_steps(loadStat->m_unknown24), m_from(loadStat->m_unknown38), m_to(loadStat->m_unknown3C)
    {
    }

    /// The bar of the level load goes on from where it stood.
    ~WarmupScreen()
    {
        loadStat->m_string0C = m_file;
        loadStat->m_string10 = m_phase;
        loadStat->m_loadCounter = m_counter;
        loadStat->m_unknown24 = m_steps;
        loadStat->m_unknown38 = m_from;
        loadStat->m_unknown3C = m_to;
    }

    static bool shown() { return loadStat->m_loadCallback != 0; }

    /// `ready` of the total are done. compiling = shaders are really made; otherwise the finished ones are only looked at. It paints
    /// at most twice a second, so this may be called often.
    void update(unsigned int ready, bool compiling)
    {
        if (!shown() || loadStat->m_inCallback)
            return;
        const std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
        if (now < m_next)
            return;
        if (ready > m_total)
            ready = m_total;
        char text[96];
        std::snprintf(text, sizeof(text), compiling ? "Compiling shaders %u/%u (first start only)" : "Checking shaders %u/%u", ready, m_total);
        loadStat->m_string10 = text;                   // the name of the phase: the engine copies it over the other one at each file it opens
        loadStat->m_string0C = text;
        loadStat->m_unknown24 = static_cast<int>(m_total);
        loadStat->m_loadCounter = static_cast<int>(ready);
        loadStat->m_unknown38 = 0.0f;
        loadStat->m_unknown3C = 0.9f;                  // a full bar takes the movie on to "validating client data", and it does not come back
        // As LoadStat::executeLoadCallback. That one is in BF2.exe and has its own clock; RendDX9.dll links none of its functions.
        const bool held = loadStat->m_unknown08;       // raised while an effect loads
        loadStat->m_unknown08 = false;
        loadStat->m_inCallback = true;
        loadStat->m_loadCallback();
        loadStat->m_inCallback = false;
        loadStat->m_unknown08 = held;
        m_next = std::chrono::steady_clock::now() + std::chrono::milliseconds(500);
    }

private:
    WarmupScreen(const WarmupScreen&);
    WarmupScreen& operator=(const WarmupScreen&);

    unsigned int m_total;
    std::string  m_file, m_phase;
    int          m_counter, m_steps;
    float        m_from, m_to;
    std::chrono::steady_clock::time_point m_next;
};

} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif
