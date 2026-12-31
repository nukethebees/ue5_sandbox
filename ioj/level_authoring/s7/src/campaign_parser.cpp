#include <ioj/levels/authoring/campaign_parser.h>

#include <ioj/levels/authoring/identifier_reader.h>
#include <ioj/levels/campaign_definition.h>
#include <ioj/levels/campaign_validation.h>
#include <ioj/s7/record_reader.h>

namespace ioj::levels::authoring {
auto parse_campaign(s7::Ast const& ast, s7::NodeIndex const root) -> CampaignDefinition {
    auto definition{s7::read<CampaignDefinition>(ast, root)};
    validate_campaign(definition);
    return definition;
}
}
