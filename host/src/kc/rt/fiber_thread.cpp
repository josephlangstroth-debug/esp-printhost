// SPDX-License-Identifier: GPL-3.0-only
// Fiber on one OS thread per fiber with a process-wide baton: a mutex, a condition variable and the pointer to the fiber allowed to run.
// Exception state belongs to the thread, so nothing needs swapping between fibers. See include/ph/kc/fiber.h.
#include <ph/kc/fiber.h>
#include <pthread.h>
#include <climits>
#include <condition_variable>
#include <exception>
#include <mutex>
#include <stdexcept>

namespace ph::kc {

struct FiberImpl {
    Fiber* self = nullptr;
    Fiber::Entry entry;
    Fiber::Options opt;
    FiberImpl* parent = nullptr;
    FiberImpl* killer = nullptr;            // who gets the baton back when the fiber ends because of kill()
    pthread_t th{};
    bool has_thread = false, started = false, dead = false, kill = false;
    double inbox = 0.0;                // the value of the switch that resumed this fiber
    std::exception_ptr pending;        // an exception of a dead child, rethrown when this fiber resumes
};

namespace {

std::mutex g_mutex;
std::condition_variable g_cv;
FiberImpl* g_running = nullptr;      // the baton holder; null until the root is adopted
FiberImpl* g_root = nullptr;         // never destroyed

// Give the baton to `target` and sleep until it comes back to `me`; then surface a kill request or a stored exception.
void transfer(FiberImpl* me, FiberImpl* target, std::unique_lock<std::mutex>& lk) {
    g_running = target;
    g_cv.notify_all();
    g_cv.wait(lk, [&] { return g_running == me; });
    if (me->kill) { me->kill = false; throw FiberKilled{}; }
    if (me->pending) { std::exception_ptr e = me->pending; me->pending = nullptr; std::rethrow_exception(e); }
}

void* thread_main(void* arg) {
    auto* me = static_cast<FiberImpl*>(arg);
    std::unique_lock<std::mutex> lk(g_mutex);
    g_cv.wait(lk, [&] { return g_running == me; });
    lk.unlock();
    std::exception_ptr ex;
    try { me->entry(); }
    catch (const FiberKilled&) {}
    catch (...) { ex = std::current_exception(); }
    me->entry = nullptr;               // destroy captured state here, outside the lock: its destructors may call back into Fiber
    lk.lock();
    me->dead = true;
    // While a kill is pending the killer waits inside kill() and gets the baton however the Entry ended: it may have swallowed the kill,
    // or thrown something else while unwinding (that exception then surfaces from kill()). Without a pending kill the parent gets it.
    FiberImpl* to = me->killer ? me->killer : me->parent;
    while (to && to->dead) to = to->parent;
    if (!to) to = g_root;
    if (ex) to->pending = ex;
    g_running = to;
    g_cv.notify_all();
    return nullptr;
}

}  // namespace

Fiber::Fiber(Entry entry, Options opt) : impl_(new FiberImpl) {
    impl_->self = this;
    impl_->entry = std::move(entry);
    impl_->opt = opt;
}

std::unique_ptr<Fiber> Fiber::create(Entry entry) { return create(std::move(entry), Options{}); }

std::unique_ptr<Fiber> Fiber::create(Entry entry, Options opt) {
    Fiber* cur = current();
    std::unique_ptr<Fiber> f(new Fiber(std::move(entry), opt));
    f->impl_->parent = cur->impl_.get();
    return f;
}

Fiber* Fiber::current() {
    std::lock_guard<std::mutex> lk(g_mutex);
    if (!g_running) {
        Fiber* root = new Fiber(nullptr, Options{});    // adopts the calling thread; leaked on purpose (its destructor would terminate)
        root->impl_->started = true;
        g_root = g_running = root->impl_.get();
    }
    return g_running->self;
}

double Fiber::switch_to(double value) {
    current();                                           // adopt the root if this is the first call
    std::unique_lock<std::mutex> lk(g_mutex);
    FiberImpl* me = g_running;
    FiberImpl* t = impl_.get();
    if (t->dead) throw std::logic_error("switch_to on a dead fiber");
    if (t == me) return value;
    t->inbox = value;
    if (!t->started) {
        pthread_attr_t attr;
        pthread_attr_init(&attr);
        size_t n = t->opt.stack_bytes < static_cast<size_t>(PTHREAD_STACK_MIN) ? static_cast<size_t>(PTHREAD_STACK_MIN) : t->opt.stack_bytes;
        pthread_attr_setstacksize(&attr, n);
        int rc = pthread_create(&t->th, &attr, thread_main, t);
        pthread_attr_destroy(&attr);
        if (rc != 0) throw std::runtime_error("fiber thread could not be created");
        t->has_thread = true;
        t->started = true;
    }
    transfer(me, t, lk);
    return me->inbox;
}

Fiber* Fiber::parent() const { return impl_->parent ? impl_->parent->self : nullptr; }
void Fiber::set_parent(Fiber* p) { impl_->parent = p ? p->impl_.get() : nullptr; }
bool Fiber::started() const { std::lock_guard<std::mutex> lk(g_mutex); return impl_->started; }
bool Fiber::dead() const { std::lock_guard<std::mutex> lk(g_mutex); return impl_->dead; }

void Fiber::kill() {
    current();
    std::unique_lock<std::mutex> lk(g_mutex);
    FiberImpl* me = g_running;
    FiberImpl* t = impl_.get();
    if (!t->started || t->dead || t == me) return;
    t->kill = true;
    t->killer = me;
    try { transfer(me, t, lk); } catch (...) { t->killer = nullptr; throw; }
    t->killer = nullptr;               // kill() is over: a victim that swallowed the kill and ran on goes back to its parent when it ends
}

Fiber::~Fiber() {
    if (!impl_) return;
    if (impl_->started && !impl_->dead) std::terminate();
    if (impl_->has_thread) pthread_join(impl_->th, nullptr);
}

}  // namespace ph::kc
