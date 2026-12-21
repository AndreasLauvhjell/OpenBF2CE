// [TEMP] [CHOSEN, not recovered] [RETIRE-WHEN: RW-missing-rails-verdict]
// Object lifecycle log: is an object created (server and client), is its mesh loaded, and is it
// drawn or rejected. Diagnostics only, no behaviour change. Off unless BF2_LOG_OBJECTS names a file.
// BF2_LOG_OBJECTS_FILTER = comma list of case-insensitive substrings (default
// "rail,train,crossing,cargowag"); the value "all" logs every object.
// Remove when the missing Karkand rails are explained (the file, its includes and the calls).
#ifndef CORE_TEMPOBJECTLOG_H
#define CORE_TEMPOBJECTLOG_H

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <vector>

namespace tempobjlog {

// Why StaticMesh::draw would return before submitting anything (mirrors drawVanilla's early outs).
enum DrawReason
{
    kDrawOk = 0,
    kRejectTransparent,
    kRejectNoVertexStream,
    kRejectRendererDisabled,
    kRejectRoadOff,
    kRejectOvergrowth,
    kDrawReasonCount
};

inline const char* drawReasonName(int reason)
{
    static const char* const names[kDrawReasonCount] = {
        "ok", "transparency<=0", "no vertex stream", "static mesh renderer disabled",
        "road flag but road drawing off", "overgrowth hidden" };
    return (reason >= 0 && reason < kDrawReasonCount) ? names[reason] : "?";
}

struct Stat
{
    unsigned int created = 0;          // createObject returned an object
    unsigned int createFailed = 0;     // createObject returned null
    unsigned int meshLoaded = 0;       // StaticMesh::postLoad ran with a usable template
    unsigned int meshNoTemplate = 0;   // postLoad found no template / no geoms
    unsigned int drawCalls = 0;        // StaticMesh::draw reached
    unsigned int rejected[kDrawReasonCount] = { 0 };
    unsigned int materialTests = 0;    // materialVisible calls
    unsigned int materialCulled = 0;   // ... that said not visible
    int firstReject = -1;
    bool cullLogged = false;
    std::map<std::string, unsigned int> events;   // note() kinds: count per kind
    std::set<std::string> meshNames;
};

struct State
{
    std::FILE* file = 0;
    bool all = false;
    std::vector<std::string> filters;
    std::mutex lock;
    std::map<std::string, Stat> stats;
    std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
    std::chrono::steady_clock::time_point lastSummary = std::chrono::steady_clock::now();
    unsigned int eventLines = 0;
    bool dirty = false;
};

inline std::string lowered(const std::string& s)
{
    std::string r = s;
    for (std::string::size_type i = 0; i < r.size(); ++i)
        r[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(r[i])));
    return r;
}

inline State& state()
{
    static State* s = 0;
    if (!s)
    {
        s = new State();
        const char* const path = std::getenv("BF2_LOG_OBJECTS");
        if (path && *path)
            s->file = std::fopen(path, "a");
        std::string filter = "rail,train,crossing,cargowag";
        const char* const f = std::getenv("BF2_LOG_OBJECTS_FILTER");
        if (f && *f)
            filter = lowered(f);
        if (filter == "all")
            s->all = true;
        else
        {
            std::string::size_type from = 0;
            while (from <= filter.size())
            {
                std::string::size_type to = filter.find(',', from);
                if (to == std::string::npos)
                    to = filter.size();
                if (to > from)
                    s->filters.push_back(filter.substr(from, to - from));
                from = to + 1;
            }
        }
        if (s->file)
        {
            std::fprintf(s->file, "[TEMP objlog] start filter=%s\n", s->all ? "all" : filter.c_str());
            std::fflush(s->file);
        }
    }
    return *s;
}

inline bool enabled()
{
    return state().file != 0;
}

inline bool matches(const std::string& name)
{
    State& s = state();
    if (!s.file)
        return false;
    if (s.all)
        return true;
    const std::string n = lowered(name);
    for (std::size_t i = 0; i < s.filters.size(); ++i)
        if (n.find(s.filters[i]) != std::string::npos)
            return true;
    return false;
}

inline double seconds()
{
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - state().start).count();
}

// Caller holds the lock. Per-event lines are capped so a wrong filter cannot flood the disk.
inline void lineLocked(const char* format, ...)
{
    State& s = state();
    if (!s.file)
        return;
    std::fprintf(s.file, "[TEMP objlog] t=%.2f ", seconds());
    std::va_list args;
    va_start(args, format);
    std::vfprintf(s.file, format, args);
    va_end(args);
    std::fputc('\n', s.file);
    std::fflush(s.file);
}

inline bool eventAllowedLocked()
{
    State& s = state();
    if (s.eventLines >= 6000)
        return false;
    ++s.eventLines;
    if (s.eventLines == 6000)
        lineLocked("event line cap (6000) reached, only summaries from here");
    return true;
}

inline void summaryLocked(const char* why)
{
    State& s = state();
    unsigned int totCreated = 0, totFailed = 0, totDraw = 0;
    for (std::map<std::string, Stat>::const_iterator it = s.stats.begin(); it != s.stats.end(); ++it)
    {
        const Stat& st = it->second;
        totCreated += st.created;
        totFailed += st.createFailed;
        totDraw += st.drawCalls;
        unsigned int rej = 0;
        for (int r = 1; r < kDrawReasonCount; ++r)
            rej += st.rejected[r];
        lineLocked("SUMMARY(%s) %s created=%u createFailed=%u meshLoaded=%u meshNoTemplate=%u "
                   "drawCalls=%u earlyOutRejected=%u materialTests=%u materialCulled=%u firstReject=%s",
                   why, it->first.c_str(), st.created, st.createFailed, st.meshLoaded, st.meshNoTemplate,
                   st.drawCalls, rej, st.materialTests, st.materialCulled,
                   st.firstReject >= 0 ? drawReasonName(st.firstReject) : "none");
        if (!st.events.empty())
        {
            std::string ev;
            for (std::map<std::string, unsigned int>::const_iterator e = st.events.begin(); e != st.events.end(); ++e)
            {
                char buf[96];
                std::snprintf(buf, sizeof(buf), "%s%s=%u", ev.empty() ? "" : ", ", e->first.c_str(), e->second);
                ev += buf;
            }
            lineLocked("SUMMARY(%s) %s events: %s", why, it->first.c_str(), ev.c_str());
        }
        if (!st.meshNames.empty())
        {
            std::string names;
            for (std::set<std::string>::const_iterator n = st.meshNames.begin(); n != st.meshNames.end(); ++n)
            {
                if (!names.empty())
                    names += ',';
                names += *n;
            }
            lineLocked("SUMMARY(%s) %s meshes: %s", why, it->first.c_str(), names.c_str());
        }
    }
    lineLocked("SUMMARY(%s) TOTAL matching templates=%u created=%u createFailed=%u drawCalls=%u",
               why, static_cast<unsigned int>(s.stats.size()), totCreated, totFailed, totDraw);
    s.dirty = false;
    s.lastSummary = std::chrono::steady_clock::now();
}

// Called from hot paths; one cheap time check, a summary at most every 5 s and only when something changed.
inline void tick(const char* why)
{
    State& s = state();
    if (!s.file || !s.dirty)
        return;
    if (std::chrono::steady_clock::now() - s.lastSummary < std::chrono::seconds(5))
        return;
    std::lock_guard<std::mutex> guard(s.lock);
    summaryLocked(why);
}

inline void levelEvent(const char* what, const std::string& detail)
{
    State& s = state();
    if (!s.file)
        return;
    std::lock_guard<std::mutex> guard(s.lock);
    if (std::string(what) == "static objects begin")
        s.stats.clear();
    lineLocked("LEVEL %s %s", what, detail.c_str());
    if (std::string(what) == "static objects end")
        summaryLocked("level load end");
    s.dirty = true;
}

// createObject result: object may be null (failure). position is optional (null = not set yet).
inline void objectCreated(const std::string& templateName, unsigned int classId, bool ok, const float* position)
{
    if (!matches(templateName))
        return;
    State& s = state();
    std::lock_guard<std::mutex> guard(s.lock);
    Stat& st = s.stats[templateName];
    if (ok)
        ++st.created;
    else
        ++st.createFailed;
    s.dirty = true;
    if (eventAllowedLocked())
    {
        if (position)
            lineLocked("CREATE %s class=%u %s at %.1f %.1f %.1f", templateName.c_str(), classId,
                       ok ? "ok" : "FAILED (null object)", position[0], position[1], position[2]);
        else
            lineLocked("CREATE %s class=%u %s (position set after creation)", templateName.c_str(), classId,
                       ok ? "ok" : "FAILED (null object)");
    }
}

// StaticMesh::postLoad. key = owner template name (or mesh name when no owner).
inline void meshLoaded(const std::string& key, const std::string& meshName, bool templateOk,
                       unsigned int geoms, unsigned int lods, bool vertexStream, bool road,
                       bool hasOwner, const float* position)
{
    if (!matches(key) && !matches(meshName))
        return;
    State& s = state();
    std::lock_guard<std::mutex> guard(s.lock);
    Stat& st = s.stats[key];
    if (templateOk)
        ++st.meshLoaded;
    else
        ++st.meshNoTemplate;
    if (!meshName.empty())
        st.meshNames.insert(meshName);
    s.dirty = true;
    if (eventAllowedLocked())
    {
        if (position)
            lineLocked("MESH %s mesh=%s template=%s geoms=%u lod0=%u vertexStream=%s road=%d owner=%d at %.1f %.1f %.1f",
                       key.c_str(), meshName.c_str(), templateOk ? "ok" : "NULL/EMPTY", geoms, lods,
                       vertexStream ? "yes" : "NO", road ? 1 : 0, hasOwner ? 1 : 0,
                       position[0], position[1], position[2]);
        else
            lineLocked("MESH %s mesh=%s template=%s geoms=%u lod0=%u vertexStream=%s road=%d owner=%d",
                       key.c_str(), meshName.c_str(), templateOk ? "ok" : "NULL/EMPTY", geoms, lods,
                       vertexStream ? "yes" : "NO", road ? 1 : 0, hasOwner ? 1 : 0);
    }
}

inline void meshDraw(const std::string& key, int reason)
{
    State& s = state();
    std::lock_guard<std::mutex> guard(s.lock);
    Stat& st = s.stats[key];
    ++st.drawCalls;
    ++st.rejected[reason];
    if (reason != kDrawOk && st.firstReject < 0)
    {
        st.firstReject = reason;
        lineLocked("FIRST-REJECT %s reason=%s", key.c_str(), drawReasonName(reason));
    }
    s.dirty = true;
}

inline void materialTest(const std::string& key, bool visible)
{
    State& s = state();
    std::lock_guard<std::mutex> guard(s.lock);
    Stat& st = s.stats[key];
    ++st.materialTests;
    if (!visible)
    {
        ++st.materialCulled;
        if (!st.cullLogged)
        {
            st.cullLogged = true;
            lineLocked("FIRST-CULL %s reason=material outside frustum", key.c_str());
        }
    }
    s.dirty = true;
}

// Counts one event of a kind for a template and prints the first three of each kind in detail.
// Callers check enabled() and matches() first. Kinds used: LOD, QUEUE, SKIP-*, SHADOWDRAW.
inline void note(const std::string& key, const char* kind, const char* format, ...)
{
    State& s = state();
    std::lock_guard<std::mutex> guard(s.lock);
    unsigned int& count = s.stats[key].events[kind];
    ++count;
    s.dirty = true;
    if (count > 3)
        return;
    char text[640];
    std::va_list args;
    va_start(args, format);
    std::vsnprintf(text, sizeof(text), format, args);
    va_end(args);
    lineLocked("%s %s #%u %s", kind, key.c_str(), count, text);
}

} // namespace tempobjlog

#endif
