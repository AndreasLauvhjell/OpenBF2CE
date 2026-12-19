// [TEMP] [CHOSEN, not recovered] The renderer side of Core/PerfData003Pass.h. Included by BF2Render.cpp only.
// [RETIRE-WHEN: 003-perf-baseline-collected]
#ifndef RENDDX9_PERFDATA003PASSES_H
#define RENDDX9_PERFDATA003PASSES_H

#include "../Core/PerfData003Pass.h"

#if !DEDICATED && defined(_WIN32)

#include <d3d9.h>

namespace dice {
namespace hfe {
namespace perfdata003 {

class PassTimer
{
public:
    static PassTimer& instance()
    {
        static PassTimer timer;
        return timer;
    }

    void begin(IDirect3DDevice9* device)
    {
        m_running = false;
        m_table = passTable();
        if (!m_table || !m_table->on)
            return;
        m_running = true;
        ++m_table->frames;
        m_lastDraws = draws();
        m_gpu = 0;
        if (device && (++m_frame & 3u) == 0)
            beginGpu(device);
        m_last = frametiming::now();
    }

    // Charges what happened since the previous call to `pass`.
    void mark(Pass pass)
    {
        if (!m_running)
            return;
        const long long n = frametiming::now();
        m_table->cpu[pass] += n - m_last;
        m_last = n;
        const unsigned int d = draws();
        m_table->draws[pass] += d - m_lastDraws;
        m_lastDraws = d;
        if (m_gpu && m_gpu->used < Marks)
        {
            m_gpu->pass[m_gpu->used] = pass;
            m_gpu->stamp[++m_gpu->used]->Issue(D3DISSUE_END);
        }
    }

    void end()
    {
        mark(PassRest);
        if (m_running && m_gpu)
        {
            m_gpu->disjoint->Issue(D3DISSUE_END);
            m_gpu->pending = true;
        }
        m_gpu = 0;
        m_running = false;
    }

    // Drops the queries: device lost, or the renderer ends. They are made again on demand.
    void release()
    {
        for (int i = 0; i < Slots; ++i)
        {
            Slot& slot = m_slots[i];
            drop(slot.disjoint);
            for (int k = 0; k <= Marks; ++k)
                drop(slot.stamp[k]);
            slot.pending = false;
        }
        drop(m_frequencyQuery);
        m_gpu = 0;
        m_created = false;
    }

private:
    enum { Slots = 4, Marks = 24 };
    struct Slot
    {
        IDirect3DQuery9* disjoint;
        IDirect3DQuery9* stamp[Marks + 1];
        int              pass[Marks];
        int              used;
        bool             pending;
    };

    PassTimer() : m_table(0), m_running(false), m_created(false), m_failed(false), m_frame(0), m_last(0), m_lastDraws(0),
                  m_gpu(0), m_frequencyQuery(0), m_frequency(0), m_slots()
    {
    }

    static void drop(IDirect3DQuery9*& query)
    {
        if (query)
            query->Release();
        query = 0;
    }

    static unsigned int draws()
    {
        const frametiming::Table* const t = frametiming::table();
        return t ? t->drawCalls : 0;
    }

    bool create(IDirect3DDevice9* device)
    {
        bool ok = SUCCEEDED(device->CreateQuery(D3DQUERYTYPE_TIMESTAMPFREQ, &m_frequencyQuery));
        for (int i = 0; ok && i < Slots; ++i)
        {
            ok = SUCCEEDED(device->CreateQuery(D3DQUERYTYPE_TIMESTAMPDISJOINT, &m_slots[i].disjoint));
            for (int k = 0; ok && k <= Marks; ++k)
                ok = SUCCEEDED(device->CreateQuery(D3DQUERYTYPE_TIMESTAMP, &m_slots[i].stamp[k]));
        }
        if (!ok)
        {
            release();
            m_failed = true;
            return false;
        }
        m_frequencyQuery->Issue(D3DISSUE_END);
        m_created = true;
        return true;
    }

    void beginGpu(IDirect3DDevice9* device)
    {
        if (m_failed || (!m_created && !create(device)))
            return;
        if (!m_frequency && m_frequencyQuery->GetData(&m_frequency, sizeof(m_frequency), D3DGETDATA_FLUSH) != S_OK)
            m_frequency = 0;
        Slot* free = 0;
        for (int i = 0; i < Slots; ++i)
        {
            collect(m_slots[i]);
            if (!m_slots[i].pending)
                free = &m_slots[i];
        }
        if (!free || !m_frequency)
            return;
        m_gpu = free;
        m_gpu->used = 0;
        m_gpu->disjoint->Issue(D3DISSUE_BEGIN);
        m_gpu->stamp[0]->Issue(D3DISSUE_END);
    }

    void collect(Slot& slot)
    {
        if (!slot.pending)
            return;
        BOOL disjoint = FALSE;
        unsigned long long stamp[Marks + 1];
        if (slot.disjoint->GetData(&disjoint, sizeof(disjoint), 0) != S_OK)
            return;
        for (int k = 0; k <= slot.used; ++k)
            if (slot.stamp[k]->GetData(&stamp[k], sizeof(stamp[k]), 0) != S_OK)
                return;
        slot.pending = false;
        if (disjoint)
            return;
        for (int k = 0; k < slot.used; ++k)
            if (stamp[k + 1] > stamp[k])
                m_table->gpuMs[slot.pass[k]] += 1000.0 * static_cast<double>(stamp[k + 1] - stamp[k])
                                              / static_cast<double>(m_frequency);
        ++m_table->gpuFrames;
    }

    PassTable*         m_table;
    bool               m_running, m_created, m_failed;
    unsigned int       m_frame;
    long long          m_last;
    unsigned int       m_lastDraws;
    Slot*              m_gpu;
    IDirect3DQuery9*   m_frequencyQuery;
    unsigned long long m_frequency;
    Slot               m_slots[Slots];
};

} } }

#define BF2_PERFDATA_BEGIN(device) ::dice::hfe::perfdata003::PassTimer::instance().begin(device)
#define BF2_PERFDATA_MARK(pass)    ::dice::hfe::perfdata003::PassTimer::instance().mark(::dice::hfe::perfdata003::pass)
#define BF2_PERFDATA_END()         ::dice::hfe::perfdata003::PassTimer::instance().end()
#define BF2_PERFDATA_RELEASE()     ::dice::hfe::perfdata003::PassTimer::instance().release()

#else

#define BF2_PERFDATA_BEGIN(device) ((void)0)
#define BF2_PERFDATA_MARK(pass)    ((void)0)
#define BF2_PERFDATA_END()         ((void)0)
#define BF2_PERFDATA_RELEASE()     ((void)0)

#endif
#endif
