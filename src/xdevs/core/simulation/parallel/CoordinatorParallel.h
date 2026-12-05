/*
 * Copyright (C) 2016-2026 José Luis Risco Martín <jlrisco@ucm.es>.
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 3 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, see
 * http://www.gnu.org/licenses/
 *
 * Contributors:
 *  - José Luis Risco Martín
 */

#ifndef SRC_XDEVS_CORE_SIMULATION_PARALLEL_COORDINATORPARALLEL_H_
#define SRC_XDEVS_CORE_SIMULATION_PARALLEL_COORDINATORPARALLEL_H_

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <exception>
#include <mutex>
#include <thread>
#include <vector>
#include "../Coordinator.h"

/**
 * Parallel root coordinator (shared memory, PDEVS semantics).
 *
 * Equivalent to xdevs.java's CoordinatorParallel. The hierarchy of
 * coordinators is built as usual, but every atomic simulator of the whole
 * tree is collected into a flat vector, so the work is distributed among
 * all the atomic models regardless of the depth of the hierarchy:
 *
 *  - lambda():  atomic output functions run in parallel; then the outputs
 *               are propagated (IC/EOC) sequentially, bottom-up.
 *  - deltfcn(): inputs are propagated (EIC) sequentially, top-down; then
 *               the atomic transition functions run in parallel. Each
 *               worker also clears the ports of the atomic models it has
 *               just processed (their outputs were already propagated in
 *               lambda), saving one synchronization barrier per iteration.
 *  - clear():   clears the ports of the coupled models (sequential).
 *
 * A pool of (numberOfThreads - 1) persistent worker threads is created; the
 * calling thread also takes part in every parallel phase. Work is split in
 * chunks that threads grab dynamically, to balance the load when only a
 * few atomic models are imminent.
 *
 * Models must be thread-safe in the sense that the atomic functions of two
 * different atomic models may run concurrently (e.g., shared static
 * counters must be atomic). The functions of a single atomic model are
 * never executed concurrently.
 */
class CoordinatorParallel : public Coordinator {
protected:
	enum class Phase { NONE, LAMBDA, DELTFCN, EXIT };

	unsigned int numberOfThreads;
	std::vector<Simulator*> atomicSimulators;
	std::vector<Coordinator*> coordinators; // Pre-order: parents before children

	// Thread pool
	std::vector<std::thread> workers;
	std::mutex mtx;
	std::condition_variable cvStart;
	std::condition_variable cvDone;
	unsigned long generation;
	unsigned int pending;
	Phase phase;
	std::atomic<std::size_t> nextIndex;
	std::size_t chunkSize;
	std::exception_ptr workerException;

	void collect(Coordinator* coordinator);
	void startWorkers();
	void stopWorkers();
	void workerLoop();
	void runPhase(Phase phase);
	void runParallel(Phase phase);
	void updateTimes();

public:
	CoordinatorParallel(SimulationClock* clock, Coupled* model, unsigned int numberOfThreads = 0);
	CoordinatorParallel(Coupled* model, unsigned int numberOfThreads = 0);
	virtual ~CoordinatorParallel();

	virtual void lambda();
	virtual void deltfcn();
	virtual void clear();

	unsigned int getNumberOfThreads() const;
	const std::vector<Simulator*>& getAtomicSimulators() const;
};

#endif /* SRC_XDEVS_CORE_SIMULATION_PARALLEL_COORDINATORPARALLEL_H_ */
