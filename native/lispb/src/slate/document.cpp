#include <lispb/slate/document.h>

#include <lispb/slate/boxes.h>
#include <lispb/slate/called_widgets.h>
#include <lispb/slate/child_id.h>
#include <lispb/slate/child_kind.h>
#include <lispb/slate/existing_widgets.h>
#include <lispb/slate/localized_values.h>
#include <lispb/slate/margins.h>
#include <lispb/slate/value_id.h>
#include <lispb/slate/value_kind.h>
#include <lispb/slate/values.h>
#include <lispb/slate/widgets.h>
#include <lispb/syntax/source_span.h>

#include <cassert>
#include <vector>

namespace lispb::slate {

auto Document::child_span(ChildId const child) const -> lispb::SourceSpan {
    auto const index{child.index()};
    switch (child.kind()) {
        case ChildKind::widget:
            return widgets.spans[index];
        case ChildKind::box:
            return boxes.spans[index];
        case ChildKind::existing:
            return existing.spans[index];
        case ChildKind::call:
            return calls.spans[index];
        case ChildKind::none:
            break;
    }
    assert(false);
    return {};
}

}
