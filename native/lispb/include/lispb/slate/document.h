#pragma once

#include <lispb/indices.h>
#include <lispb/slate/arguments.h>
#include <lispb/slate/bindings.h>
#include <lispb/slate/box_slots.h>
#include <lispb/slate/boxes.h>
#include <lispb/slate/called_widgets.h>
#include <lispb/slate/child_id.h>
#include <lispb/slate/declarations.h>
#include <lispb/slate/existing_widgets.h>
#include <lispb/slate/functions.h>
#include <lispb/slate/localized_values.h>
#include <lispb/slate/margins.h>
#include <lispb/slate/named_slots.h>
#include <lispb/slate/parameters.h>
#include <lispb/slate/value_id.h>
#include <lispb/slate/values.h>
#include <lispb/slate/widgets.h>
#include <lispb/syntax/source_span.h>

#include <vector>
namespace lispb::slate {

struct Document {
    Widgets widgets;
    Boxes boxes;
    ExistingWidgets existing;
    CalledWidgets calls;
    Values values;
    LocalizedValues localized;
    Margins margins;
    Arguments arguments;
    NamedSlots named_slots;
    BoxSlots box_slots;
    Bindings bindings;
    Parameters parameters;
    Functions functions;
    Declarations declarations;
    std::vector<ValueId> value_lists;
    std::vector<float> margin_values;

    [[nodiscard]] auto child_span(ChildId const child) const -> lispb::SourceSpan;
};

}
