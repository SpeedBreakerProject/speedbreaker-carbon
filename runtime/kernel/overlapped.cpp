// SpeedBreaker runtime. GPL-3.0-or-later (see COPYING).
#include <stdafx.h>
#include "overlapped.h"
#include "dispatcher.h"
#include "function.h"

#include <cpu/guest_thread.h>

namespace
{
    // Made on the thread's first use, not as each thread starts. A thread_local
    // with a constructor that does work runs it from the exe's TLS callback, under
    // the loader lock, on every thread that starts in the process: Windows' own and
    // an injected DLL's too, some before the C runtime is set up. std::deque's
    // constructor allocates even when empty (its iterator proxy); if that fails (the
    // C runtime's heap not set up yet) it is std::terminate, then abort(): a fast
    // fail Windows Error Reporting gets (0xC0000409) with the loader lock still held,
    // so the game's own threads never start (Carbon v0.1.3/v0.1.4 on Windows, about
    // 4 % of launches on the test laptop).
    thread_local std::unique_ptr<apc::Queue> t_apcs;

    apc::Queue& Apcs()
    {
        if (!t_apcs)
            t_apcs = std::make_unique<apc::Queue>();
        return *t_apcs;
    }
}

apc::Queue& ThreadApcs()
{
    return Apcs();
}

uint32_t DeliverApcs(const char* where)
{
    if (!t_apcs || t_apcs->Pending() == 0)
        return 0;
    return t_apcs->Deliver([where](const apc::Apc& a)
    {
        fprintf(stderr, "[apc] running %08X(%08X, %08X, %08X) on thread %08X (%s)\n", a.routine, a.context, a.arg1,
            a.arg2, GuestThread::GetCurrentThreadId(), where);
        GuestToHostFunction<void>(a.routine, a.context, a.arg1, a.arg2);
    });
}

void CompleteOverlapped(XXOVERLAPPED* overlapped, uint32_t result, uint32_t extendedError, uint32_t length)
{
    overlapped->Error = result;
    overlapped->dwExtendedError = extendedError;
    overlapped->Length = length;
    uint32_t event = overlapped->hEvent;
    if (event != 0 && IsKernelObject(event))
        if (auto* e = dynamic_cast<EventObject*>(GetKernelObject(event)))
            e->Set();
    if (uint32_t routine = overlapped->pCompletionRoutine; routine != 0)
    {
        // Xenia: thread->EnqueueApc(routine, result, length, overlapped).
        uint32_t guest = g_memory.MapVirtual(overlapped);
        Apcs().Enqueue({ routine, result, length, guest });
        fprintf(stderr, "[apc] completion routine %08X queued on thread %08X (overlapped %08X, result %08X)\n", routine,
            GuestThread::GetCurrentThreadId(), guest, result);
    }
}
