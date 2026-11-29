#include "common/threads.h"

#include <atomic>
#include <cerrno>
#include <chrono> // IWYU pragma: keep
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <memory>
#include <thread>

#include <sys/syscall.h>
#include <unistd.h>


namespace Common {

static wait_poll_func_t g_cond_wait_poll_callback = nullptr;

static std::thread::id g_main_thread;

void InitializeThreads() {
	g_main_thread = std::this_thread::get_id();
}

void Thread::SleepMicro(uint32_t micros) {
	SleepNano(uint64_t {micros} * 1000);
}

void Thread::SleepNano(uint64_t nanos) {
	if (nanos == 0) {
		return;
	}
	constexpr uint64_t NANOS_PER_SEC = 1000000000;
	// An absolute deadline preserves the requested sleep across signal interruptions.
	timespec deadline {};
	clock_gettime(CLOCK_MONOTONIC, &deadline);
	auto target_nsec = static_cast<uint64_t>(deadline.tv_nsec) + nanos;
	deadline.tv_sec += static_cast<time_t>(target_nsec / NANOS_PER_SEC);
	deadline.tv_nsec = static_cast<long>(target_nsec % NANOS_PER_SEC);
	while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &deadline, nullptr) == EINTR) {
	}
}

bool Thread::IsMainThread() {
	return g_main_thread == std::this_thread::get_id();
}

bool Thread::RunAtTopClock(const char* off_env) {
	if (const char* v = std::getenv(off_env); v != nullptr && std::strcmp(v, "0") == 0) {
		return true;
	}
	struct {
		uint32_t size, policy;
		uint64_t flags;
		int32_t  nice;
		uint32_t priority;
		uint64_t runtime, deadline, period;
		uint32_t util_min, util_max;
	} attr {};
	attr.size     = sizeof(attr);
	attr.flags    = 0x18u | 0x20u; // SCHED_FLAG_KEEP_ALL | SCHED_FLAG_UTIL_CLAMP_MIN
	attr.util_min = 1024;
	return syscall(SYS_sched_setattr, 0, &attr, 0) == 0;
}

int Thread::GetThreadIdUnique() {
	static std::atomic<int> counter = 0;
	static thread_local int tid     = ++counter;
	return tid;
}


void CondVar::Wait(Mutex* mutex) {
	auto* callback = g_cond_wait_poll_callback;
	if (callback == nullptr) {
		m_cv.wait(mutex->m_mutex);
	} else if (!WaitFor(mutex, 10000)) {
		mutex->Unlock();
		callback();
		mutex->Lock();
	}
}

void CondVar::SetWaitPollCallback(wait_poll_func_t callback) {
	g_cond_wait_poll_callback = callback;
}

bool CondVar::WaitFor(Mutex* mutex, uint32_t micros) {
	return m_cv.wait_for(mutex->m_mutex, std::chrono::microseconds(micros)) ==
	       std::cv_status::no_timeout;
}

} // namespace Common
