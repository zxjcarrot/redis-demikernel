/**
 * performance_timer.c - Implementation of the performance timer
 */

#include "performance_timer.h"
#include <stdlib.h>

// Global variables
ThreadRegistry g_threadRegistry = {
    .entries = {{0}},  // Fix: Double braces for nested initializers
    .count = 0,
    .mutex = PTHREAD_MUTEX_INITIALIZER
};
__thread ThreadTiming* t_timing = NULL;
bool g_enabled = true;

// Initialize the performance timer system
void pt_initialize(void) {
    // Mutex is already initialized as PTHREAD_MUTEX_INITIALIZER
    g_enabled = true;
    g_threadRegistry.count = 0;
}

// Cleanup resources
void pt_cleanup(void) {
    pthread_mutex_destroy(&g_threadRegistry.mutex);
    
    // Free thread-local storage for all threads
    for (size_t i = 0; i < g_threadRegistry.count; i++) {
        ThreadEntry* entry = &g_threadRegistry.entries[i];
        if (entry->active && entry->timing) {
            free(entry->timing);
            entry->timing = NULL;
            entry->active = false;
        }
    }
}

// Register the current thread with the registry
void pt_register_thread(void) {
    // Allocate thread-local storage if not already done
    if (t_timing == NULL) {
        t_timing = (ThreadTiming*)malloc(sizeof(ThreadTiming));
        if (t_timing == NULL) {
            fprintf(stderr, "Failed to allocate thread timing memory\n");
            return;
        }
        
        // Initialize the thread-local storage
        memset(t_timing, 0, sizeof(ThreadTiming));
        for (int i = 0; i < PT_MAX_FUNCTIONS; i++) {
            t_timing->activeTimers[i] = false;
        }
    }
    
    pthread_mutex_lock(&g_threadRegistry.mutex);
    
    // Add to registry if not full
    if (g_threadRegistry.count < PT_MAX_THREADS) {
        ThreadEntry* entry = &g_threadRegistry.entries[g_threadRegistry.count];
        entry->id = pthread_self();
        entry->timing = t_timing;
        entry->active = true;
        g_threadRegistry.count++;
    } else {
        fprintf(stderr, "Thread registry full, cannot register thread\n");
    }
    
    pthread_mutex_unlock(&g_threadRegistry.mutex);
}

// Ensure the current thread is registered
void pt_ensure_registered(void) {
    static __thread bool registered = false;
    if (!registered) {
        pt_register_thread();
        registered = true;
    }
}

// Get current time with high precision
struct timespec pt_get_current_time(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts;
}

// Calculate elapsed nanoseconds between two timespec structs
uint64_t pt_calculate_elapsed_ns(const struct timespec* start, const struct timespec* end) {
    return (end->tv_sec - start->tv_sec) * 1000000000ULL + (end->tv_nsec - start->tv_nsec);
}

// Start timing for a function
void pt_start(int id) {
    if (!g_enabled || id >= PT_MAX_FUNCTIONS || id < 0) return;
    
    pt_ensure_registered();
    t_timing->startTimes[id] = pt_get_current_time();
    t_timing->activeTimers[id] = true;
}

// End timing for a function and record stats
void pt_end(int id) {
    if (!g_enabled || id >= PT_MAX_FUNCTIONS || id < 0 || !t_timing->activeTimers[id]) return;
    
    struct timespec endTime = pt_get_current_time();
    uint64_t elapsed = pt_calculate_elapsed_ns(&t_timing->startTimes[id], &endTime);
    
    // Update thread-local stats
    t_timing->stats[id].totalTime += elapsed;
    t_timing->stats[id].callCount++;
    
    // Reset active state
    t_timing->activeTimers[id] = false;
}

// Record a pre-calculated time in nanoseconds
void pt_record(int id, uint64_t nanoseconds) {
    if (!g_enabled || id >= PT_MAX_FUNCTIONS || id < 0) return;
    
    pt_ensure_registered();
    t_timing->stats[id].totalTime += nanoseconds;
    t_timing->stats[id].callCount++;
}

// Enable/disable timing globally
void pt_enable(bool enabled) {
    g_enabled = enabled;
}

// Get thread-local average time
double pt_get_thread_local_average_time(int id) {
    if (id < 0 || id >= PT_MAX_FUNCTIONS || t_timing == NULL) return 0.0;
    
    uint64_t callCount = t_timing->stats[id].callCount;
    if (callCount > 0) {
        return (double)t_timing->stats[id].totalTime / callCount;
    }
    return 0.0;
}

// Get thread-local call count
uint64_t pt_get_thread_local_call_count(int id) {
    if (id < 0 || id >= PT_MAX_FUNCTIONS || t_timing == NULL) return 0;
    return t_timing->stats[id].callCount;
}

// Reset thread-local stats for a function
void pt_reset_thread_local_stats(int id) {
    if (id < 0 || id >= PT_MAX_FUNCTIONS || t_timing == NULL) return;
    t_timing->stats[id].totalTime = 0;
    t_timing->stats[id].callCount = 0;
}

// Reset all thread-local stats
void pt_reset_all_thread_local_stats(void) {
    if (t_timing == NULL) return;
    
    for (int i = 0; i < PT_MAX_FUNCTIONS; i++) {
        t_timing->stats[i].totalTime = 0;
        t_timing->stats[i].callCount = 0;
    }
}

// Helper function to aggregate stats across all threads
void pt_aggregate_stats(TimingStats* result) {
    memset(result, 0, sizeof(TimingStats) * PT_MAX_FUNCTIONS);
    
    pthread_mutex_lock(&g_threadRegistry.mutex);
    
    for (size_t i = 0; i < g_threadRegistry.count; i++) {
        ThreadEntry* entry = &g_threadRegistry.entries[i];
        if (entry->active && entry->timing) {
            for (int j = 0; j < PT_MAX_FUNCTIONS; j++) {
                result[j].totalTime += entry->timing->stats[j].totalTime;
                result[j].callCount += entry->timing->stats[j].callCount;
            }
        }
    }
    
    pthread_mutex_unlock(&g_threadRegistry.mutex);
}

// Print a comprehensive report of all function timings
void pt_print_report(void) {
    pt_ensure_registered();
    
    // Get aggregated stats
    TimingStats stats[PT_MAX_FUNCTIONS];
    pt_aggregate_stats(stats);
    
    fprintf(stderr, "=== Performance Timing Report ===\n");
    fprintf(stderr, "%-10s%-15s%-20s%-20s\n", "ID", "Calls", "Total Time (ns)", "Avg Time (ns)");
    
    for (int i = 0; i < PT_MAX_FUNCTIONS; i++) {
        if (stats[i].callCount > 0) {
            double avgTime = stats[i].callCount > 0 ? 
                (double)stats[i].totalTime / stats[i].callCount : 0.0;
                
            fprintf(stderr, "ID: %d, Calls: %lu, Total Time: %lu, Avg Time: %.2f\n", 
                   i, stats[i].callCount, stats[i].totalTime, avgTime);
        }
    }
    fprintf(stderr, "=== Performance Timing Report ===\n");
    fflush(stderr);
}

// Get aggregated average time for a specific function
double pt_get_average_time(int id) {
    if (id < 0 || id >= PT_MAX_FUNCTIONS) return 0.0;
    
    pt_ensure_registered();
    
    TimingStats stats[PT_MAX_FUNCTIONS];
    pt_aggregate_stats(stats);
    
    if (stats[id].callCount > 0) {
        return (double)stats[id].totalTime / stats[id].callCount;
    }
    return 0.0;
}

// Get aggregated call count for a specific function
uint64_t pt_get_call_count(int id) {
    if (id < 0 || id >= PT_MAX_FUNCTIONS) return 0;
    
    pt_ensure_registered();
    
    TimingStats stats[PT_MAX_FUNCTIONS];
    pt_aggregate_stats(stats);
    
    return stats[id].callCount;
}

// Cleanup function for PT_TIME_SCOPE macro
void pt_cleanup_scope(bool* active) {
    if (*active) {
        // Need to access the scope id through an external way
        // since it's not accessible here
        
        // Fix: We can't directly access the scope id in this function
        // This function needs to be modified along with the PT_TIME_SCOPE macro
        
        // For now, just mark as inactive
        *active = false;
    }
}