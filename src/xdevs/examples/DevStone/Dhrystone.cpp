#include "Dhrystone.h"
#include <chrono>

Dhrystone::Dhrystone() {}

// Busy-waits (keeps the CPU busy) during the given amount of seconds.
// Thread-safe: it does not use global state.
void Dhrystone::execute(double seconds, bool printResults) {
	if (seconds <= 0) {
		return;
	}
	auto end = std::chrono::steady_clock::now() + std::chrono::duration<double>(seconds);
	volatile unsigned long counter = 0;
	while (std::chrono::steady_clock::now() < end) {
		counter = counter + 1;
	}
}

