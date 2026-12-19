// [TEMP] [CHOSEN, not recovered] Client rows of the 003 performance data log, beside Core/PerfLog003.h (which has the
// frame percentiles, threads and machine load). About every two seconds:
//   [state]   on foot, in a vehicle (which), dead; position; field of view; lens (PiP) on
//   [frame]   fps; frames with 0, 1, 2 and 3 or more game ticks and their mean time; where the main thread waits (cap,
//             present, GPU fence); meshes drawn per type; players the server sends, on foot and in vehicles
//   [pass]    per render pass: CPU ms / GPU ms / draw calls, per frame (GPU -1: no answer from the driver)
//   [objects] every fifth time: objects in the world per type, and how many of them the server sends now
// Each line has the local time and the map. File: BF2_LOG_PERFDATA, else the BF2_FRAME_TIMING_LOG name with
// "frame-timing" replaced by "perfdata". Switch: openbf2.debug.perfData 0|1, default 1.
// [RETIRE-WHEN: 003-perf-baseline-collected]
#ifndef CORE_PERFDATA003_H
#define CORE_PERFDATA003_H

#if !DEDICATED && defined(_WIN32)

#include "PerfLog003.h"         // consoleValue, the map name
#include "PerfData003Pass.h"
#include "PerfData003Switch.h"
#include "PerfData003Writer.h"
#include "Ids.h"
#include "../Game/Objects/IObject.h"
#include "../Game/Objects/IObjectTemplate.h"
#include "../Game/Objects/IPlayer.h"
#include "../IO/Network/INetworkable.h"
#include "../Scene/Object/ObjectManager.h"

namespace dice {
namespace hfe {
namespace perfdata003 {

inline const char* typeOf(world::IObject* object)
{
    if (object->queryInterface(world::IID_IProjectileObject))
        return "projectile";
    if (object->getTemplate() && object->getTemplate()->getClassID() == world::CID_SoldierTemplate)
        return "soldier";
    if (object->queryInterface(world::IID_IPlayerControlObject))
        return "vehicle";
    return "other";
}

inline bool sentByServer(world::IObject* object)
{
    io::INetworkable* const networkable = object->getNetworkable();
    return networkable && networkable->m_ghostActive;
}

class ClientRows
{
public:
    ClientRows() : m_writer(0), m_applied(false), m_seq(0), m_rows(0), m_frames(0), m_last(0)
    {
        clear();
    }

    // Once per frame, in front of frametiming::endFrame().
    void frame(int ticks, world::IPlayer* player)
    {
        const bool wanted = get();
        if (wanted != m_applied)
        {
            m_applied = wanted;
            frametiming::setUser(static_cast<frametiming::User>(128), wanted);
            if (PassTable* const passes = passTable())
                passes->on = wanted ? 1 : 0;
            m_last = 0;
            clear();
        }
        if (!wanted)
            return;
        const frametiming::Table* const table = frametiming::table();
        if (!table)
            return;
        if (table->reportSeq != m_seq)
        {
            m_seq = table->reportSeq;
            if (m_frames)
                row(player);
            clear();
        }
        const long long n = frametiming::now();
        if (m_last)
        {
            const int kind = ticks < 0 ? 0 : (ticks > 3 ? 3 : ticks);
            ++m_frames;
            ++m_tickFrames[kind];
            m_tickMs[kind] += 1000.0 * static_cast<double>(n - m_last) / static_cast<double>(table->frequency);
        }
        m_last = n;
        // endFrame clears the probes after a report; this call runs in front of it.
        m_meshes[0] = table->probe[frametiming::PrMeshStaticCount];
        m_meshes[1] = table->probe[frametiming::PrMeshBundledCount];
        m_meshes[2] = table->probe[frametiming::PrMeshSkinnedCount];
    }

private:
    void clear()
    {
        m_frames = 0;
        for (int i = 0; i < 4; ++i)
        {
            m_tickFrames[i] = 0;
            m_tickMs[i] = 0.0;
        }
        m_meshes[0] = m_meshes[1] = m_meshes[2] = 0;
        if (PassTable* const passes = passTable())
        {
            const int on = passes->on;
            std::memset(passes, 0, sizeof(*passes));
            passes->on = on;
        }
    }

    void row(world::IPlayer* player)
    {
        if (!m_writer)
            m_writer = new Writer("BF2_FRAME_TIMING_LOG", "frame-timing", "perfdata-client.log");
        if (!m_writer->ok())
            return;
        char head[160];
        perflog003::stamp(head, sizeof(head));
        std::string text;
        char piece[700];

        // The player.
        const char* state = "none";
        std::string what = "-";
        Vec3 at = { 0.0f, 0.0f, 0.0f };
        if (player)
        {
            world::IObject* const vehicle = player->getVehicle();
            if (!player->getIsAlive() || !vehicle)
                state = "dead";
            else
            {
                at = vehicle->getAbsolutePosition();
                const char* const type = typeOf(vehicle);
                state = std::strcmp(type, "soldier") == 0 ? "foot" : type;
                if (vehicle->getTemplate())
                    what = vehicle->getTemplate()->getName();
            }
        }
        const std::string lens = perflog003::consoleValue("renderer.pipScopeZoomFov");
        add(text, piece, _snprintf(piece, sizeof(piece), "[state] %s | %s %s | pos %.1f %.1f %.1f | fov %.3f | lens %d\n", head,
            state, what.c_str(), at.x, at.y, at.z, player ? player->getFov() : 0.0f,
            !lens.empty() && std::atof(lens.c_str()) > 0.0 ? 1 : 0));

        // Frames, waits, meshes, players.
        const frametiming::Snapshot* const snap = frametiming::snapshot();
        unsigned int foot = 0, seated = 0, players = 0;
        if (world::playerManager)
        {
            const std::list<world::IPlayer*>& all = world::playerManager->getPlayers();
            for (std::list<world::IPlayer*>::const_iterator it = all.begin(); it != all.end(); ++it)
            {
                ++players;
                world::IObject* const body = (*it)->getVehicle();
                if (!body || !sentByServer(body))
                    continue;
                if (std::strcmp(typeOf(body), "soldier") == 0) ++foot; else ++seated;
            }
        }
        const double perFrame = 1.0 / m_frames;
        add(text, piece, _snprintf(piece, sizeof(piece),
            "[frame] %s | fps %.1f | ticks per frame 0: %u (%.2f ms) 1: %u (%.2f ms) 2: %u (%.2f ms) 3+: %u (%.2f ms)"
            " | wait cap %.3f present %.3f fence %.3f | meshes static %.1f bundled %.1f skinned %.1f"
            " | players %u sent on foot %u seated %u\n",
            head, snap ? snap->fps : 0.0, m_tickFrames[0], mean(0), m_tickFrames[1], mean(1), m_tickFrames[2], mean(2),
            m_tickFrames[3], mean(3), snap ? snap->capWaitMs : 0.0, snap ? snap->presentMs : 0.0, snap ? snap->fenceMs : 0.0,
            m_meshes[0] * perFrame, m_meshes[1] * perFrame, m_meshes[2] * perFrame, players, foot, seated));

        // Render passes.
        const PassTable* const passes = passTable();
        if (passes && passes->frames)
        {
            add(text, piece, _snprintf(piece, sizeof(piece), "[pass] %s | cpu ms/gpu ms/draws |", head));
            LARGE_INTEGER frequency;
            QueryPerformanceFrequency(&frequency);
            for (int i = 0; i < PassCount; ++i)
                add(text, piece, _snprintf(piece, sizeof(piece), " %s %.3f/%.3f/%.1f", passName(i),
                    1000.0 * static_cast<double>(passes->cpu[i]) / static_cast<double>(frequency.QuadPart) / passes->frames,
                    passes->gpuFrames ? passes->gpuMs[i] / passes->gpuFrames : -1.0,
                    static_cast<double>(passes->draws[i]) / passes->frames));
            add(text, piece, _snprintf(piece, sizeof(piece), " | frames %u gpu frames %u\n", passes->frames, passes->gpuFrames));
        }

        if (m_rows++ % 5 == 0 && world::objectManager)
        {
            unsigned int all[4] = { 0, 0, 0, 0 }, sent[4] = { 0, 0, 0, 0 };
            const std::map<unsigned int, world::IObject*>& objects = world::objectManager->getAllObjectsFromGrid();
            for (std::map<unsigned int, world::IObject*>::const_iterator it = objects.begin(); it != objects.end(); ++it)
            {
                if (!it->second)
                    continue;
                const char first = typeOf(it->second)[0];
                const int type = first == 's' ? 0 : (first == 'v' ? 1 : (first == 'p' ? 2 : 3));
                ++all[type];
                if (sentByServer(it->second))
                    ++sent[type];
            }
            add(text, piece, _snprintf(piece, sizeof(piece),
                "[objects] %s | in the world/sent: soldiers %u/%u vehicles %u/%u projectiles %u/%u other %u/%u\n", head,
                all[0], sent[0], all[1], sent[1], all[2], sent[2], all[3], sent[3]));
        }
        m_writer->write(text);
    }

    double mean(int kind) const { return m_tickFrames[kind] ? m_tickMs[kind] / m_tickFrames[kind] : 0.0; }

    template <size_t N>
    static void add(std::string& text, char (&piece)[N], int length)
    {
        if (length < 0 || length >= static_cast<int>(N))    // cut off: keep the line end
        {
            piece[N - 2] = '\n';
            piece[N - 1] = '\0';
        }
        text += piece;
    }

    Writer*      m_writer;
    bool         m_applied;
    unsigned int m_seq;
    unsigned int m_rows;
    unsigned int m_frames;
    unsigned int m_tickFrames[4];
    double       m_tickMs[4];
    long long    m_meshes[3];
    long long    m_last;
};

inline void frame(int ticks, world::IPlayer* player)
{
    static ClientRows rows;
    rows.frame(ticks, player);
}

} } }

#endif
#endif
