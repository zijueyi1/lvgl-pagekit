/*
 * demo_pages.h - the gallery the kernel is demonstrated with
 *
 * Responsibility: declare the six demo pages and the builder that constructs them.
 * Does not: navigate on its own; the shell drives the routes.
 * Called by: main.cpp.
 * Context: LVGL thread.
 */
#ifndef PAGEKIT_DEMO_PAGES_H
#define PAGEKIT_DEMO_PAGES_H

#include "pagekit/navigator.h"
#include "pagekit/page_builder.h"

namespace demo {

/* Number of pages in the gallery; also the length of page_names(). */
int page_count();

/* Page names, in ring order. Stable for the life of the process. */
const char* const* page_names();

/* Install every page into `navigator`. Returns how many succeeded. */
int install_all(pagekit::Navigator& navigator);

/* Push the next page in the ring from `from`, carrying a payload when that page
 * expects one. Shared by the page button and the shell's auto mode so both routes
 * go through one piece of ring knowledge. */
bool advance(pagekit::Navigator& navigator, const char* from);

/* The builder the navigator asks for page instances. */
pagekit::PageBuilder& builder();

}  // namespace demo

#endif /* PAGEKIT_DEMO_PAGES_H */
