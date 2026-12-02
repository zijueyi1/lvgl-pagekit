/*
 * nav_registry.cpp - page pool, history bookkeeping, per-page policy
 *
 * Responsibility: create pages through the builder, keep them in a fixed pool,
 * keep the history as a bounded array, and expose the small policy setters a page
 * calls from on_configure().
 * Does not: run phases, start animations, or delete root objects - nav_lifecycle
 * owns teardown so there is exactly one place that frees a widget tree.
 * Called by: product startup (install), and Navigator's own routes.
 * Context: LVGL thread only; install/uninstall must not be called from a hook.
 *
 * The pool and the history are arrays for the same reason: a navigation kernel
 * that can fail to allocate while the user is tapping is a navigation kernel
 * that loses taps. Capacity is a compile-time decision (nav_conf.h), and the
 * static_asserts there make an over-request fail the build instead of the demo.
 */
#include <cstring>

#include "pagekit/trace.h"
#include "pagekit/navigator.h"

namespace pagekit {

PageNode::~PageNode()
{
    if (root_ != nullptr) {
        /* The registry tears pages down through the phase machine, so a live root
         * here means someone deleted a page behind the navigator's back. Report it
         * instead of calling lv_obj_del on a tree that may be mid-animation. */
        NAV_LOGE(TraceModule::Registry, "destroy", "name=%s cause=live_root",
                 name_ != nullptr ? name_ : "?");
    }
}

void PageNode::set_keep_alive(bool on)
{
    /* Asking for an explicit cache policy means you no longer want the automatic
     * one: two policies fighting over the same page is how a "memory leak" report
     * turns out to be a page that never unloaded. */
    keep_alive_ = on;
    auto_cache_ = false;
}

void PageNode::set_auto_cache(bool on)
{
    auto_cache_ = on;
}

void PageNode::set_transition(Transition kind, uint16_t duration_ms, lv_anim_path_cb_t curve)
{
    spec_.kind = kind;
    spec_.duration_ms = duration_ms;
    spec_.curve = curve;
}

Navigator::Navigator(PageBuilder* builder)
    : builder_(builder)
{
    set_default_transition();
}

Navigator::~Navigator()
{
    clear_history(false);
}

PageNode* Navigator::find_in_pool(const char* page_name) const
{
    if (page_name == nullptr) {
        return nullptr;
    }
    for (uint8_t i = 0; i < pool_count_; ++i) {
        PageNode* page = pool_[i];
        if (page != nullptr && page->name_ != nullptr && std::strcmp(page->name_, page_name) == 0) {
            return page;
        }
    }
    return nullptr;
}

PageNode* Navigator::find_in_history(const char* page_name) const
{
    if (page_name == nullptr) {
        return nullptr;
    }
    for (uint8_t i = 0; i < depth_; ++i) {
        PageNode* page = history_[i];
        if (page != nullptr && page->name_ != nullptr && std::strcmp(page->name_, page_name) == 0) {
            return page;
        }
    }
    return nullptr;
}

bool Navigator::install(const char* type_name, const char* page_name)
{
    if (builder_ == nullptr) {
        NAV_LOGE(TraceModule::Registry, "install", "type=%s cause=no_builder",
                 type_name != nullptr ? type_name : "?");
        return false;
    }
    if (type_name == nullptr) {
        NAV_LOGE(TraceModule::Registry, "install", "cause=no_type_name");
        return false;
    }

    const char* name = page_name != nullptr ? page_name : type_name;

    if (find_in_pool(name) != nullptr) {
        NAV_LOGE(TraceModule::Registry, "install", "name=%s cause=already_installed", name);
        return false;
    }

    PageNode* page = builder_->create(type_name);
    if (page == nullptr) {
        NAV_LOGE(TraceModule::Registry, "install", "type=%s cause=unknown_type", type_name);
        return false;
    }

    /* Identity first: a page's hooks log its name, so the name has to be valid
     * before on_configure() runs. */
    page->root_ = nullptr;
    page->owner_ = this;
    page->name_ = name;
    page->id_ = static_cast<uint8_t>(pool_count_ + 1);
    page->user_ = nullptr;
    page->phase_ = PagePhase::Dormant;
    page->keep_alive_ = false;
    page->auto_cache_ = true;
    page->entering_ = false;
    page->leaving_ = false;
    page->animating_ = false;
    page->incoming_ = Snapshot{};
    page->spec_ = TransitionSpec{};

    if (!attach(page, name)) {
        delete page;
        return false;
    }

    page->on_configure();

    NAV_LOGI(TraceModule::Registry, "install", "name=%s type=%s id=%u", name, type_name,
             static_cast<unsigned>(page->id_));
    return true;
}

bool Navigator::attach(PageNode* page, const char* page_name)
{
    if (page == nullptr || page_name == nullptr) {
        return false;
    }

    if (find_in_pool(page_name) != nullptr) {
        NAV_LOGE(TraceModule::Registry, "attach", "name=%s cause=already_installed", page_name);
        return false;
    }

    if (pool_count_ >= kPoolCapacity) {
        NAV_LOGE(TraceModule::Registry, "attach", "name=%s cause=pool_full capacity=%u",
                 page_name, static_cast<unsigned>(kPoolCapacity));
        return false;
    }

    page->owner_ = this;
    page->name_ = page_name;
    pool_[pool_count_++] = page;
    return true;
}

bool Navigator::detach(const char* page_name)
{
    PageNode* page = find_in_pool(page_name);
    if (page == nullptr) {
        NAV_LOGE(TraceModule::Registry, "detach", "name=%s cause=not_installed", page_name);
        return false;
    }

    for (uint8_t i = 0; i < pool_count_; ++i) {
        if (pool_[i] != page) {
            continue;
        }
        for (uint8_t j = i; j + 1 < pool_count_; ++j) {
            pool_[j] = pool_[j + 1];
        }
        --pool_count_;
        pool_[pool_count_] = nullptr;
        page->owner_ = nullptr;
        if (page == root_page_) {
            root_page_ = nullptr;
        }
        return true;
    }

    return false;
}

bool Navigator::uninstall(const char* page_name)
{
    NAV_LOGI(TraceModule::Registry, "uninstall", "name=%s",
             page_name != nullptr ? page_name : "?");

    PageNode* page = find_in_pool(page_name);
    if (page == nullptr) {
        NAV_LOGE(TraceModule::Registry, "uninstall", "name=%s cause=not_installed",
             page_name != nullptr ? page_name : "?");
        return false;
    }

    if (find_in_history(page_name) != nullptr) {
        NAV_LOGE(TraceModule::Registry, "uninstall", "name=%s cause=on_history", page_name);
        return false;
    }

    if (!detach(page_name)) {
        return false;
    }

    /* A parked page still owns a widget tree; walk it out through the phase
     * machine so teardown happens in one place. */
    if (page->root_ != nullptr) {
        NAV_LOGI(TraceModule::Registry, "uninstall", "name=%s parked=1", page_name);
        release_snapshot(&page->incoming_);
        page->keep_alive_ = false;
        page->phase_ = PagePhase::Released;
        settle(page);
    }

    delete page;
    NAV_LOGI(TraceModule::Registry, "uninstall_done", "name=%s", page_name);
    return true;
}

bool Navigator::record(PageNode* page)
{
    if (page == nullptr) {
        return false;
    }

    if (depth_ == 0) {
        root_page_ = page;
    }

    if (depth_ >= kHistoryDepth) {
        /* Drop the oldest intermediate page, never the root: losing the entry
         * point is a dead end, losing a stale middle page costs one rebuild. */
        PageNode* evicted = history_[1];
        NAV_LOGW(TraceModule::Registry, "history", "cause=overflow depth=%u dropped=%s",
                 static_cast<unsigned>(depth_),
                 evicted != nullptr && evicted->name_ != nullptr ? evicted->name_ : "?");
        for (uint8_t i = 2; i < kHistoryDepth; ++i) {
            history_[i - 1] = history_[i];
        }
        --depth_;
        history_[depth_] = nullptr;

        if (evicted != nullptr) {
            if (evicted == previous_) {
                previous_ = nullptr;
            }
            if (evicted == active_) {
                active_ = nullptr;
            }
            release_page(evicted);
        }
    }

    history_[depth_++] = page;
    return true;
}

PageNode* Navigator::history_top() const
{
    return depth_ == 0 ? nullptr : history_[depth_ - 1];
}

PageNode* Navigator::history_below_top() const
{
    return depth_ < 2 ? nullptr : history_[depth_ - 2];
}

void Navigator::clear_history(bool keep_bottom)
{
    while (depth_ > 0) {
        if (depth_ == 1 && keep_bottom) {
            previous_ = nullptr;
            break;
        }

        PageNode* page = history_[depth_ - 1];
        if (page != nullptr) {
            release_page(page);
        }
        history_[depth_ - 1] = nullptr;
        --depth_;
    }

    if (depth_ == 0) {
        root_page_ = nullptr;
    }
}

const char* Navigator::active_name() const
{
    return active_ != nullptr && active_->name_ != nullptr ? active_->name_ : kNoPage;
}

const char* Navigator::previous_name() const
{
    return previous_ != nullptr && previous_->name_ != nullptr ? previous_->name_ : kNoPage;
}

void Navigator::set_default_transition(Transition kind, uint16_t duration_ms,
                                       lv_anim_path_cb_t curve)
{
    default_spec_.kind = kind;
    default_spec_.duration_ms = duration_ms;
    default_spec_.curve = curve;

    NAV_LOGI(TraceModule::Transition, "default", "kind=%s ms=%u", transition_name(kind),
             static_cast<unsigned>(duration_ms));
}

}  // namespace pagekit
