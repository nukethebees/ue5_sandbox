#include <ioj/levels/authoring/campaign_parser.h>

#include "reader_diagnostics.h"
#include <ioj/expected.h>
#include <ioj/levels/authoring/identifier_reader.h>
#include <ioj/levels/campaign_definition.h>
#include <ioj/levels/campaign_validation.h>
#include <ioj/s7/record_reader.h>

namespace ioj::levels::authoring {
auto parse_campaign(s7::Ast const& ast, s7::NodeIndex const root) -> CampaignDefinitionReadResult {
    auto definition{s7::read<CampaignDefinition>(s7::Reader{ast}, root, "campaign")
                        .transform_error(detail::diagnostics)};
    if (definition) {
        if (auto valid{validate_campaign(*definition)}; !valid) {
            return ioj::err<CampaignDefinitionReadResult>(std::move(valid.error()));
        }
    }
    return definition;
}
}
