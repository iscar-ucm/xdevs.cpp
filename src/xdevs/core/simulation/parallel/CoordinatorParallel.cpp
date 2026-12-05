/*
 * CoordinatorParallel.cpp
 *
 *  Created on: 5 de dic. de 2026
 *      Author: jlrisco
 */

#include <algorithm>
#include "CoordinatorParallel.h"

CoordinatorParallel::CoordinatorParallel(SimulationClock* clock, Coupled* model, unsigned int numberOfThreads)
	: Coordinator(clock, model, ""),
	  numberOfThreads(numberOfThreads),
	  generation(0),
	  pending(0),
	  phase(Phase::NONE),
	  nextIndex(0),
	  chunkSize(1),
	  workerException(nullptr) {
	if (this->numberOfThreads == 0) {
		this->numberOfThreads = std::max(1u, std::thread::hardware_concurrency());
	}
	collect(this);
	// Several chunks per thread to balance the load dynamically
	chunkSize = std::max<std::size_t>(1, atomicSimulators.size() / (8 * this->numberOfThreads));
	startWorkers();
}

CoordinatorParallel::CoordinatorParallel(Coupled* model, unsigned int numberOfThreads)
	: CoordinatorParallel(new SimulationClock(), model, numberOfThreads) {
	ownedClock = clock;
}

CoordinatorParallel::~CoordinatorParallel() {
	stopWorkers();
}

void CoordinatorParallel::collect(Coordinator* coordinator) {
	coordinators.push_back(coordinator);
	for (auto simulator : coordinator->getSimulators()) {
		if (Coordinator* child = dynamic_cast<Coordinator*>(simulator)) {
			collect(child);
		} else if (Simulator* atomic = dynamic_cast<Simulator*>(simulator)) {
			atomicSimulators.push_back(atomic);
		}
	}
}

void CoordinatorParallel::startWorkers() {
	// The calling thread also works, so we need numberOfThreads - 1 workers
	for (unsigned int i = 1; i < numberOfThreads; ++i) {
		workers.emplace_back(&CoordinatorParallel::workerLoop, this);
	}
}

void CoordinatorParallel::stopWorkers() {
	{
		std::lock_guard<std::mutex> lock(mtx);
		phase = Phase::EXIT;
		++generation;
	}
	cvStart.notify_all();
	for (auto& worker : workers) {
		if (worker.joinable()) {
			worker.join();
		}
	}
	workers.clear();
}

void CoordinatorParallel::workerLoop() {
	unsigned long seen = 0;
	while (true) {
		Phase current;
		{
			std::unique_lock<std::mutex> lock(mtx);
			cvStart.wait(lock, [&] { return generation != seen; });
			seen = generation;
			current = phase;
		}
		if (current == Phase::EXIT) {
			return;
		}
		std::exception_ptr error = nullptr;
		try {
			runPhase(current);
		} catch (...) {
			error = std::current_exception();
		}
		{
			std::lock_guard<std::mutex> lock(mtx);
			if (error && !workerException) {
				workerException = error;
			}
			if (--pending == 0) {
				cvDone.notify_one();
			}
		}
	}
}

void CoordinatorParallel::runPhase(Phase current) {
	const std::size_t n = atomicSimulators.size();
	while (true) {
		std::size_t start = nextIndex.fetch_add(chunkSize, std::memory_order_relaxed);
		if (start >= n) {
			return;
		}
		std::size_t end = std::min(n, start + chunkSize);
		if (current == Phase::LAMBDA) {
			for (std::size_t i = start; i < end; ++i) {
				atomicSimulators[i]->lambda();
			}
		} else if (current == Phase::DELTFCN) {
			for (std::size_t i = start; i < end; ++i) {
				atomicSimulators[i]->deltfcn();
				// Outputs were already propagated and inputs consumed:
				atomicSimulators[i]->clear();
			}
		}
	}
}

void CoordinatorParallel::runParallel(Phase current) {
	nextIndex.store(0, std::memory_order_relaxed);
	if (workers.empty()) {
		runPhase(current);
		return;
	}
	{
		std::lock_guard<std::mutex> lock(mtx);
		phase = current;
		pending = static_cast<unsigned int>(workers.size());
		workerException = nullptr;
		++generation;
	}
	cvStart.notify_all();
	std::exception_ptr error = nullptr;
	try {
		runPhase(current);
	} catch (...) {
		error = std::current_exception();
	}
	{
		// Waiting on the mutex also makes the workers' writes visible here
		std::unique_lock<std::mutex> lock(mtx);
		cvDone.wait(lock, [&] { return pending == 0; });
		if (!error) {
			error = workerException;
		}
	}
	if (error) {
		std::rethrow_exception(error);
	}
}

void CoordinatorParallel::updateTimes() {
	// Reverse pre-order: children are updated before their parents
	double t = clock->getTime();
	for (auto it = coordinators.rbegin(); it != coordinators.rend(); ++it) {
		(*it)->setTL(t);
		(*it)->setTN(t + (*it)->ta());
	}
}

void CoordinatorParallel::lambda() {
	runParallel(Phase::LAMBDA);
	// Bottom-up: inner EOCs must be propagated before outer ICs/EOCs
	for (auto it = coordinators.rbegin(); it != coordinators.rend(); ++it) {
		(*it)->propagateOutput();
	}
}

void CoordinatorParallel::deltfcn() {
	// Top-down: outer EICs must be propagated before inner EICs
	for (auto coordinator : coordinators) {
		coordinator->propagateInput();
	}
	runParallel(Phase::DELTFCN);
	updateTimes();
}

void CoordinatorParallel::clear() {
	// Atomic ports were already cleared in deltfcn(); clear coupled ports
	for (auto coordinator : coordinators) {
		Coupled* coupled = coordinator->getModel();
		for (auto port : coupled->getInPorts()) {
			port->clear();
		}
		for (auto port : coupled->getOutPorts()) {
			port->clear();
		}
	}
}

unsigned int CoordinatorParallel::getNumberOfThreads() const {
	return numberOfThreads;
}

const std::vector<Simulator*>& CoordinatorParallel::getAtomicSimulators() const {
	return atomicSimulators;
}
