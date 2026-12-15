/**
 * @file    test_smoke.c
 * @brief   Test khói cho khung kiểm thử trên PC (P0).
 * @details Ca 1 luôn đúng. Ca 2 cố ý làm một TEST_ASSERT sai, kiểm tra bộ đếm
 *          lỗi tăng đúng 1 và TEST_SUMMARY() khi đó trả mã thoát 1, rồi xóa
 *          lỗi cố ý đó để chương trình vẫn thoát 0.
 */
#include "test_util.h"

/**
 * @brief   Ca luôn đúng: các macro so sánh chạy được.
 * @return  Không có.
 */
static void test_always_passes(void)
{
    TEST_ASSERT(true);
    TEST_ASSERT_EQ_U(2U + 2U, 4U);
    TEST_ASSERT_EQ_STR("ALRT", "ALRT");
}

/**
 * @brief   Ca kiểm tra TEST_ASSERT thật sự đếm lỗi và mã thoát phản ánh lỗi.
 * @return  Không có.
 */
static void test_failure_is_counted(void)
{
    const uint32_t failures_before = g_test_failures;

    (void)printf("  (lỗi FAIL ngay dưới đây là cố ý)\n");
    TEST_ASSERT(false);
    const uint32_t failures_after = g_test_failures;
    const int32_t exit_code_with_failure = (int32_t)TEST_SUMMARY();

    /* Xóa lỗi cố ý trước khi kiểm tra, để các kiểm tra dưới đây được tính đúng. */
    g_test_failures = failures_before;

    TEST_ASSERT_EQ_U(failures_after - failures_before, 1U);
    TEST_ASSERT(exit_code_with_failure == 1);
}

/**
 * @brief   Chạy mọi ca test.
 * @return  0 nếu mọi ca qua, 1 nếu có ca lỗi (kiểu int theo chuẩn C cho main).
 */
int main(void)
{
    RUN_TEST(test_always_passes);
    RUN_TEST(test_failure_is_counted);
    return TEST_SUMMARY();
}
