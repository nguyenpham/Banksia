#ifndef CPPTIME_H_
#define CPPTIME_H_

/**
 * The MIT License (MIT)
 *
 * Copyright (c) 2015 Michael Egli
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
 * THE SOFTWARE.
 *
 * \author    Michael Egli
 * \copyright Michael Egli
 * \date      11-Jul-2015
 *
 * \file cpptime.h
 *
 * C++11 timer component
 * =====================
 *
 * A portable, header-only C++11 timer component.
 *
 * Overview
 * --------
 *
 * This component can be used to manage a set of timeouts. It is implemented in
 * pure C++11. It is therefore very portable given a compliant compiler.
 *
 * A timeout can be added with one of the `add` functions, and removed with the
 * `remove` function. A timeout can be either one-shot or periodic. In case a
 * timeout is one-shot, the callback is invoked once and the timeout event is
 * then automatically removed. If the timer is periodic, it is never
 * automatically removed, but always renewed.
 *
 * Removing a timeout is possible even from within the callback.
 *
 * Timeout Units
 * -------------
 *
 * The preferred functions for adding timeouts are those that take a
 * `std::chrono::...` argument. However, for convenience, there is also an API
 * that takes a uint64_t. When using this API, all values are expected to be
 * given in microseconds (us).
 *
 * For periodic timeouts, a separate timeout can be specified for the initial
 * (first) timeout, and the periodicity after that.
 *
 * To avoid drifts, times are added by simply adding the period to the intially
 * calculated (or provided) time. Also, we use `wait until` type of API to wait
 * for a timeout instead of a `wait for` API.
 *
 * Data Structure
 * --------------
 *
 * Internally, a std::vector is used to store timeout events. The timer_id
 * returned from the `add` functions are used as index to this vector.
 *
 * In addition, a std::multiset is used that holds all time points when
 * timeouts expire.
 *
 * Using a vector to store timeout events has some implications. It is very
 * fast to remove an event, because the timer_id is the vector's index. On the
 * other hand, this makes it also more complicated to manage the timer_ids. The
 * current solution is to keep track of ids that are freed in order to re-use
 * them. A stack is used for this.
 *
 * Examples
 * --------
 *
 * More examples can be found in the `tests` folder.
 *
 * ~~~
 * CppTime::Timer t;
 * t.add(std::chrono::seconds(1), [](CppTime::timer_id){ std::cout << "got it!"; });
 * std::this_thread::sleep_for(std::chrono::seconds(2));
 * ~~~
 */

// Includes
#include <functional>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <chrono>
#include <algorithm>
#include <vector>
#include <stack>
#include <set>
#include <memory>

namespace CppTime
{

// Public types
using timer_id = std::size_t;
using handler_t = std::function<void(timer_id)>;
using clock = std::chrono::steady_clock;
using timestamp = std::chrono::time_point<clock>;
using duration = std::chrono::microseconds;

// Private definitions. Do not rely on this namespace.
namespace detail
{

// The event structure that holds the information about a timer.
struct Event {
	timer_id id;
	timestamp start;
	duration period;
	handler_t handler;
	bool valid;
	Event()
	    : id(0), start(duration::zero()), period(duration::zero()), handler(nullptr), valid(false)
	{
	}
	template <typename Func>
	Event(timer_id id, timestamp start, duration period, Func &&handler)
	    : id(id), start(start), period(period), handler(std::forward<Func>(handler)), valid(true)
	{
	}
	Event(Event &&r) = default;
	Event &operator=(Event &&ev) = default;
	Event(const Event &r) = delete;
	Event &operator=(const Event &r) = delete;
};

// A time event structure that holds the next timeout and a reference to its
// Event struct.
struct Time_event {
	timestamp next;
	timer_id ref;
};

inline bool operator<(const Time_event &l, const Time_event &r)
{
	return l.next < r.next;
}

} // end namespace detail

class Timer
{
	using scoped_m = std::unique_lock<std::mutex>;

	// Local change: everything the worker thread touches lives in a State
	// that the thread co-owns through a shared_ptr. A timer callback runs ON
	// the worker thread, and a callback may destroy the Timer (JsonMaker::
	// completed() and GameMng::stopTicking() both do, when a run finishes
	// inside a tick). The destructor then cannot join -- that is joining
	// ourselves, EDEADLK, which std::thread turns into an uncaught exception
	// -- so it detaches. The earlier fix stopped there, but run() went on to
	// re-lock the mutex of the freed Timer once the callback returned: an
	// uncaught std::system_error from mutex::lock, i.e. an abort. MoonRiver
	// died that way right after "jsonMaker.completedTask" when
	// adding an engine. With the State kept alive by the thread itself, run()
	// sees `done` on that same lock and returns without touching the Timer.
	struct State {
		std::mutex m;
		std::condition_variable cond;

		// Use to terminate the timer thread.
		bool done = false;

		// The vector that holds all active events.
		std::vector<detail::Event> events;
		// Sorted queue that has the next timeout at its top.
		std::multiset<detail::Time_event> time_events;

		// A list of ids to be re-used. If possible, ids are used from this pool.
		std::stack<CppTime::timer_id> free_ids;
	};

	std::shared_ptr<State> s;
	std::thread worker;

public:
	Timer() : s{std::make_shared<State>()}, worker{}
	{
		worker = std::thread([state = s]{ run(state); });
	}

	~Timer()
	{
		scoped_m lock(s->m);
		s->done = true;
		lock.unlock();
		s->cond.notify_all();
		if(worker.get_id() == std::this_thread::get_id()) {
			// Called from a callback: the worker still holds the State and
			// frees it when it returns. Do not clear the events here -- one of
			// them is the callback that is running.
			worker.detach();
		}
		else if(worker.joinable()) {
			worker.join();
		}
	}

	/**
	 * Add a new timer.
	 *
	 * \param when The time at which the handler is invoked.
	 * \param handler The callable that is invoked when the timer fires.
	 * \param period The periodicity at which the timer fires. Only used for periodic timers.
	 */
	timer_id add(
	    const timestamp &when, handler_t &&handler, const duration &period = duration::zero())
	{
		scoped_m lock(s->m);
		timer_id id = 0;
		// Add a new event. Prefer an existing and free id. If none is available, add
		// a new one.
		if(s->free_ids.empty()) {
			id = s->events.size();
			detail::Event e(id, when, period, std::move(handler));
			s->events.push_back(std::move(e));
		} else {
			id = s->free_ids.top();
			s->free_ids.pop();
			detail::Event e(id, when, period, std::move(handler));
			s->events[id] = std::move(e);
		}
		s->time_events.insert(detail::Time_event{when, id});
		lock.unlock();
		s->cond.notify_all();
		return id;
	}

	/**
	 * Overloaded `add` function that uses a `std::chrono::duration` instead of a
	 * `time_point` for the first timeout.
	 */
	template <class Rep, class Period>
	inline timer_id add(const std::chrono::duration<Rep, Period> &when, handler_t &&handler,
	    const duration &period = duration::zero())
	{
		return add(clock::now() + std::chrono::duration_cast<std::chrono::microseconds>(when),
		    std::move(handler), period);
	}

	/**
	 * Overloaded `add` function that uses a uint64_t instead of a `time_point` for
	 * the first timeout and the period.
	 */
	inline timer_id add(const uint64_t when, handler_t &&handler, const uint64_t period = 0)
	{
		return add(duration(when), std::move(handler), duration(period));
	}

	/**
	 * Removes the timer with the given id.
	 */
	bool remove(timer_id id)
	{
		scoped_m lock(s->m);
		// <= not <: an id equal to events.size() is one past the end, and the
		// original `<` let it through to events[id].valid = false.
		if(s->events.size() == 0 || s->events.size() <= id) {
			return false;
		}
		s->events[id].valid = false;
		auto it = std::find_if(s->time_events.begin(), s->time_events.end(),
		    [&](const detail::Time_event &te) { return te.ref == id; });
		if(it != s->time_events.end()) {
			s->free_ids.push(it->ref);
			s->time_events.erase(it);
		}
		lock.unlock();
		s->cond.notify_all();
		return true;
	}

private:
	// Static, and given its own reference to the State: it must not touch the
	// Timer object, which a callback may have destroyed (see State).
	static void run(std::shared_ptr<State> state)
	{
		State &st = *state;
		scoped_m lock(st.m);

		while(!st.done) {

			if(st.time_events.empty()) {
				// Wait for work
				st.cond.wait(lock);
			} else {
				detail::Time_event te = *st.time_events.begin();
				if(CppTime::clock::now() >= te.next) {

					// Remove time event
					st.time_events.erase(st.time_events.begin());

					// Invoke the handler
					lock.unlock();
					st.events[te.ref].handler(te.ref);
					lock.lock();

					if(st.done) {
						// The callback destroyed the Timer.
						break;
					}

					if(st.events[te.ref].valid && st.events[te.ref].period.count() > 0) {
						// The event is valid and a periodic timer.
						te.next += st.events[te.ref].period;
						st.time_events.insert(te);
					} else {
						// The event is either no longer valid because it was removed in the
						// callback, or it is a one-shot timer.
						st.events[te.ref].valid = false;
						st.free_ids.push(te.ref);
					}
				} else {
					st.cond.wait_until(lock, te.next);
				}
			}
		}
	}
};

} // end namespace CppTime

#endif // CPPTIME_H_
