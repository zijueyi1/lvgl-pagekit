/*
 * pagekit/page_builder.h - the factory a product implements once
 *
 * Responsibility: turn a type name into a page instance.
 * Does not: own the instance (the registry does) or know when pages are shown.
 * Called by: Navigator::install().
 * Context: LVGL thread only.
 *
 * The interface takes a type name rather than a template parameter on purpose:
 * page classes then never have to be visible to the kernel, so a product can keep
 * them in a private include directory and link the kernel as a prebuilt archive.
 */
#ifndef PAGEKIT_PAGE_BUILDER_H
#define PAGEKIT_PAGE_BUILDER_H

namespace pagekit {

class PageNode;

class PageBuilder {
public:
    virtual ~PageBuilder() = default;

    /* Return a heap-allocated page, or null when the type name is unknown. The
     * registry takes ownership of whatever comes back. */
    virtual PageNode* create(const char* type_name) = 0;
};

}  // namespace pagekit

#endif /* PAGEKIT_PAGE_BUILDER_H */
