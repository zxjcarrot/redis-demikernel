/**
 * performance_timer.h - A high-performance timer with thread-local storage 
 * and nanosecond precision, implemented in C
 */

#ifndef PERFORMANCE_TIMER_H
#define PERFORMANCE_TIMER_H

#include <stdint.h>
#include <stdbool.h>
#include <time.h>
#include <stdio.h>
#include <stddef.h>
#include <pthread.h>
#include <string.h>

#define PT_DEMI_INPUT_PACKET 0
#define PT_DEMI_SEND_PACKET 1
#define PT_DEMI_XMIT_FRAME 2
#define PT_DEMI_APP_READ 3
#define PT_DEMI_APP_WRITE 4
#define PT_DEMI_APP_EXEC 5


#define PT_MAX_FUNCTIONS 1024 // Adjust based on your needs
#define PT_MAX_THREADS 128

// Forward declarations
typedef struct PerformanceTimerTimingStats TimingStats;
typedef struct PerformanceTimerThreadTiming ThreadTiming;
typedef struct PerformanceTimerThreadEntry ThreadEntry;
typedef struct PerformanceTimerThreadRegistry ThreadRegistry;

// Timing statistics for a single function
struct PerformanceTimerTimingStats {
    uint64_t totalTime;  // Total time in nanoseconds
    uint64_t callCount;  // Number of times the function was called
};

// Thread-local timing storage
struct PerformanceTimerThreadTiming {
    TimingStats stats[PT_MAX_FUNCTIONS];
    struct timespec startTimes[PT_MAX_FUNCTIONS];
    bool activeTimers[PT_MAX_FUNCTIONS];
};

// Thread registry entry
struct PerformanceTimerThreadEntry {
    pthread_t id;
    ThreadTiming* timing;
    bool active;
};

// Thread registry for aggregation
struct PerformanceTimerThreadRegistry {
    ThreadEntry entries[PT_MAX_THREADS];
    size_t count;
    pthread_mutex_t mutex;
};

// Global variables
extern ThreadRegistry g_threadRegistry;
extern __thread ThreadTiming* t_timing;
extern bool g_enabled;

// Function declarations

/**
 * Initialize the performance timer system
 * Must be called at program startup before any timer operations
 */
void pt_initialize(void);

/**
 * Cleanup and free resources
 * Should be called at program exit
 */
void pt_cleanup(void);

/**
 * Start timing for a function
 * @param id Function identifier
 */
void pt_start(int id);

/**
 * End timing for a function and record stats
 * @param id Function identifier
 */
void pt_end(int id);

/**
 * Record a pre-calculated time in nanoseconds
 * @param id Function identifier
 * @param nanoseconds Time to record
 */
void pt_record(int id, uint64_t nanoseconds);

/**
 * Enable or disable timing globally
 * @param enabled Whether to enable timing
 */
void pt_enable(bool enabled);

/**
 * Get thread-local average time
 * @param id Function identifier
 * @return Average time in nanoseconds
 */
double pt_get_thread_local_average_time(int id);

/**
 * Get thread-local call count
 * @param id Function identifier
 * @return Number of calls
 */
uint64_t pt_get_thread_local_call_count(int id);

/**
 * Reset thread-local stats for a function
 * @param id Function identifier
 */
void pt_reset_thread_local_stats(int id);

/**
 * Reset all thread-local stats
 */
void pt_reset_all_thread_local_stats(void);

/**
 * Print a comprehensive report of all function timings
 */
void pt_print_report(void);

/**
 * Get aggregated average time for a specific function across all threads
 * @param id Function identifier
 * @return Average time in nanoseconds
 */
double pt_get_average_time(int id);

/**
 * Get aggregated call count for a specific function across all threads
 * @param id Function identifier
 * @return Number of calls
 */
uint64_t pt_get_call_count(int id);

/**
 * Get current time with high precision
 * @return Current time as timespec
 */
struct timespec pt_get_current_time(void);

/**
 * Calculate elapsed nanoseconds between two timespec structs
 * @param start Start time
 * @param end End time
 * @return Elapsed nanoseconds
 */
uint64_t pt_calculate_elapsed_ns(const struct timespec* start, const struct timespec* end);

/**
 * Register the current thread for timing
 */
void pt_register_thread(void);

/**
 * Ensure the current thread is registered for timing
 */
void pt_ensure_registered(void);

/**
 * Helper function for cleanup in scope timing
 * This is an internal function and should not be called directly
 */
void pt_cleanup_scope(bool* active);

/**
 * Macro to help with scope-based timing
 * Not a true RAII equivalent, but simpler alternative to start/end
 */
#define PT_TIME_SCOPE_START(id) \
    int _pt_scope_id_##id = (id); \
    pt_start(_pt_scope_id_##id);

/**
 * End scope-based timing
 * Must be paired with PT_TIME_SCOPE_START
 */
#define PT_TIME_SCOPE_END(id) \
    pt_end(_pt_scope_id_##id);

/* 
 * Improved version of scope-based timing
 */
typedef struct {
    int id;
    bool active;
} PtScopeData;

// Cleanup helper for scope data
static inline void _pt_cleanup_scope_data(PtScopeData* data) {
    if (data->active) {
        pt_end(data->id);
    }
}

/* 
 * A convenience macro for scope-based timing that works better than the previous approach
 * Usage:
 *   {
 *     PT_TIME_SCOPE(123);
 *     // code to time
 *   } // timing automatically ends when scope exits
 */
#define PT_TIME_SCOPE(id) \
    PtScopeData _pt_scope_data##__LINE__ __attribute__((cleanup(_pt_cleanup_scope_data))) = { \
        .id = (id), \
        .active = true \
    }; \
    pt_start(_pt_scope_data##__LINE__.id);

#endif // PERFORMANCE_TIMER_H