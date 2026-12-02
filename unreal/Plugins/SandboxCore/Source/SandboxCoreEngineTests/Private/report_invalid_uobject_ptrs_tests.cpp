#include <SandboxCore/error_msg.h>
#include <SandboxCoreEngine/uobject_utils.h>

#include <CQTest.h>
#include <UObject/Package.h>
#include <UObject/UObjectGlobals.h>

TEST_CLASS(ReportInvalidUObjectPtrs, "SandboxCoreEngine.UnitTests")
{
    TEST_METHOD(ValidPointersDoNotProduceAnError)
    {
        auto const test_valid_object{GetTransientPackage()};

        auto const error_msg{ioj::report_invalid_uobject_ptrs({
            SANDBOX_NAMED_UOBJECT_PTR(test_valid_object),
        })};

        TestRunner->TestFalse(TEXT("Valid pointers are accepted"), error_msg.has_error());
        TestRunner->TestTrue(TEXT("The error message remains empty"), error_msg.message.IsEmpty());
    }

    TEST_METHOD(InvalidPointersReportTheirNames)
    {
        auto const test_valid_object{GetTransientPackage()};

        auto const error_msg{ioj::report_invalid_uobject_ptrs({
            SANDBOX_NAMED_UOBJECT_PTR(test_valid_object),
            SANDBOX_NAMED_UOBJECT_PTR(first_invalid_object),
        })};

        TestRunner->TestTrue(TEXT("Invalid pointers are reported"), error_msg.has_error());
        TestRunner->TestTrue(TEXT("The invalid pointer name is included"),
                             error_msg.message.Contains(TEXT("first_invalid_object")));
        TestRunner->TestFalse(TEXT("Valid pointer names are omitted"),
                              error_msg.message.Contains(TEXT("test_valid_object")));
    }

  private:
    UObject const* first_invalid_object{nullptr};
};
