#include "player/application_errors.h"
#include "player/application_queue.h"

#include <gtest/gtest.h>

namespace ioj::tests {
static_assert(ApplicationWork::storage.encoded_bits == 32);
static_assert(sizeof(ApplicationWork) == 4);

TEST(ApplicationQueue, KeepsErrorHandlesInPublicationOrderAcrossControlEvents) {
    ApplicationErrors errors;
    auto const first{errors.add(ApplicationError::OpenProfiles, "profiles")};
    auto const second{errors.add(ApplicationError::LoadLevel, "level")};

    ApplicationQueue queue;
    queue.recover_to_main_menu(second);
    queue.order.push_back(ApplicationWork::make_ready());
    queue.recover_to_main_menu(first);

    ASSERT_EQ(queue.order.size(), 3u);
    ASSERT_EQ(queue.order[0].kind(), LoopControl::RecoverToMainMenu);
    EXPECT_EQ(errors.message(queue.order[0].recover_to_main_menu()), "level");
    EXPECT_EQ(queue.order[1].kind(), LoopControl::Ready);
    ASSERT_EQ(queue.order[2].kind(), LoopControl::RecoverToMainMenu);
    EXPECT_EQ(errors.reason(queue.order[2].recover_to_main_menu()), ApplicationError::OpenProfiles);
}
}
