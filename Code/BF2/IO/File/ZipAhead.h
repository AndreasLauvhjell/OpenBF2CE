// [CHOSEN, not recovered] Read-ahead of packed files (openbf2.mt.zipAhead). Before the renderer loads a level's meshes
// and textures it names the files it is about to open, in that order. A few threads unpack them, each with a minizip
// handle of its own, and the stream that is opened later only copies the finished bytes. Loose files are not read ahead.
// Every object of the engine stays with the main thread; a thread here sees an archive's file name and one entry record,
// which do not change while the list is open.
#ifndef BF2_IO_FILE_ZIPAHEAD_H
#define BF2_IO_FILE_ZIPAHEAD_H

#include "ZipArchive.h"

#include <condition_variable>
#include <deque>
#include <map>
#include <mutex>
#include <new>
#include <string>
#include <thread>
#include <vector>

namespace dice {
namespace hfe {
namespace io {

class ZipAhead
{
public:
    ZipAhead() : m_next(0), m_waiting(0), m_stop(false) {}

    bool open() const { return !m_threads.empty(); }

    /// Main thread. Queues one entry; the threads start with the first.
    void add(const ZipArchive& archive, const ZipArchive::Entry& entry)
    {
        std::unique_lock<std::mutex> lock(m_mutex);
        if (m_byEntry.count(&entry))
            return;
        m_jobs.push_back(Job());
        Job& job = m_jobs.back();
        job.file = archive.getFilename();
        job.entry = &entry;
        m_byEntry[&entry] = &job;
        if (m_threads.empty())
        {
            m_stop = false;
            const unsigned int logical = std::thread::hardware_concurrency();
            const unsigned int count = logical > 10 ? 6 : logical > 4 ? 3 : 1;
            for (unsigned int i = 0; i < count; ++i)
                m_threads.push_back(std::thread(&ZipAhead::run, this));
        }
        lock.unlock();
        m_wake.notify_one();
    }

    /// Main thread. The entry's bytes, now owned by the caller (delete[]), or null: the caller then unpacks it itself.
    char* take(const ZipArchive::Entry& entry)
    {
        std::unique_lock<std::mutex> lock(m_mutex);
        const std::map<const ZipArchive::Entry*, Job*>::iterator found = m_byEntry.find(&entry);
        if (found == m_byEntry.end())
            return 0;
        Job& job = *found->second;
        m_byEntry.erase(found);
        while (job.state == Running)
            m_done.wait(lock);
        if (job.state == Queued)
        {
            job.state = Taken;              // no thread has come to it
            return 0;
        }
        char* const data = job.data;
        job.data = 0;
        if (job.state == Ready)
            m_waiting -= entry.info.uncompressed_size;
        job.state = Taken;
        lock.unlock();
        m_wake.notify_all();
        return data;
    }

    /// Main thread. Ends the threads and drops what nobody opened.
    void close()
    {
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_stop = true;
        }
        m_wake.notify_all();
        for (size_t i = 0; i < m_threads.size(); ++i)
            m_threads[i].join();
        m_threads.clear();
        for (std::deque<Job>::iterator job = m_jobs.begin(); job != m_jobs.end(); ++job)
            delete[] job->data;
        m_jobs.clear();
        m_byEntry.clear();
        m_next = 0;
        m_waiting = 0;
    }

private:
    enum State { Queued, Running, Ready, Failed, Taken };
    struct Job
    {
        Job() : entry(0), data(0), state(Queued) {}
        std::string              file;
        const ZipArchive::Entry* entry;
        char*                    data;
        State                    state;
    };

    // Unpacked bytes that may wait for the main thread. The 32-bit client has little room.
    static size_t limit() { return sizeof(void*) == 8 ? 256u << 20 : 48u << 20; }

    void run()
    {
        std::map<std::string, ZipArchive::FileHandle> handles;
        std::unique_lock<std::mutex> lock(m_mutex);
        for (;;)
        {
            while (!m_stop && (m_next >= m_jobs.size() || m_waiting >= limit()))
                m_wake.wait(lock);
            if (m_stop)
                return;
            Job& job = m_jobs[m_next++];    // a deque keeps its elements' places when it grows
            if (job.state != Queued)
                continue;
            job.state = Running;
            const unsigned int size = job.entry->info.uncompressed_size;
            m_waiting += size;
            lock.unlock();
            char* const data = unpack(handles, job, size);
            lock.lock();
            job.data = data;
            job.state = data ? Ready : Failed;
            if (!data)
                m_waiting -= size;
            m_done.notify_all();
        }
    }

    static char* unpack(std::map<std::string, ZipArchive::FileHandle>& handles, const Job& job, unsigned int size)
    {
        ZipArchive::FileHandle& handle = handles[job.file];
        if (!handle.fileHandle && !handle.init(job.file))
            return 0;
        unz_file_pos position = job.entry->pos;
        if (unzGoToFilePos(handle.fileHandle, &position) != UNZ_OK || unzOpenCurrentFile(handle.fileHandle) != UNZ_OK)
            return 0;
        char* data = new (std::nothrow) char[size ? size : 1];
        if (data && unzReadCurrentFile(handle.fileHandle, data, size) != static_cast<int>(size))
        {
            delete[] data;
            data = 0;
        }
        unzCloseCurrentFile(handle.fileHandle);
        return data;
    }

    std::mutex               m_mutex;
    std::condition_variable  m_wake;        // for the threads
    std::condition_variable  m_done;        // for the main thread
    std::deque<Job>          m_jobs;
    std::map<const ZipArchive::Entry*, Job*> m_byEntry;
    size_t                   m_next;
    size_t                   m_waiting;
    bool                     m_stop;
    std::vector<std::thread> m_threads;
};

/// The program's one list. Only the main thread calls it.
ZipAhead& zipAhead();

} // namespace io
} // namespace hfe
} // namespace dice

#endif
