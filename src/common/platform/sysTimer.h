#ifndef KYTY_COMMON_PLATFORM_SYSTIMER_H_
#define KYTY_COMMON_PLATFORM_SYSTIMER_H_

#include "common/common.h"

#include <algorithm>
#include <cstdint>
#include <ctime>


struct SysFileTimeStruct {
	// Nanoseconds preserve sub-second file timestamps.
	time_t time;
	long   nanos;
	bool is_invalid;
};


inline int64_t SysFileTimeToNs(const SysFileTimeStruct& f) {
	return int64_t {f.time} * 1000000000 + f.nanos;
}


#endif /* KYTY_COMMON_PLATFORM_SYSTIMER_H_ */
