/* SPDX-License-Identifier: LicenseRef-CSSL-1.0 */
#include "gtest/gtest.h"
extern "C" void test_possib_delivery(void);
TEST(PosSibDelivery, DirectAndF1ApplyTheSamePayload)
{
  test_possib_delivery();
}
