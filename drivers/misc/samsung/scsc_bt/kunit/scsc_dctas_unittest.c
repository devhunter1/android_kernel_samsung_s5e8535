/******************************************************************************
 *                                                                            *
 * Copyright (c) 2022 Samsung Electronics Co., Ltd. All rights reserved       *
 *                                                                            *
 * Bluetooth Driver Unittest for KUNIT                                        *
 *                                                                            *
 ******************************************************************************/
#include <kunit/test.h>


/******************************************************************************
 * Mock
 ******************************************************************************/
#ifndef UNUSED
#define UNUSED(x)		((void)(x))
#endif

#define SHMEM_WIFI 17
static void __iomem *mock_shmem_base_ptr = NULL;
static size_t mock_shmem_size = 0;

// function definition
unsigned long mock_cp_shmem_get_base(u32 idx)
{
	UNUSED(idx);

	if (!mock_shmem_base_ptr) {
		return (unsigned long)0x12340000;
	}
	return (unsigned long)mock_shmem_base_ptr;
}

void __iomem *mock_cp_shmem_get_nc_region(unsigned long base, u32 size)
{
	UNUSED(base);

	if (!mock_shmem_base_ptr) {
		mock_shmem_size = size > 0 ? size : 4096;
		mock_shmem_base_ptr = kcalloc(1, mock_shmem_size, GFP_KERNEL);
		if (!mock_shmem_base_ptr) {
			return NULL;
		}
	}
	return mock_shmem_base_ptr;
}

u32 mock_cp_shmem_get_size(u32 idx)
{
	UNUSED(idx);

	return mock_shmem_size > 0 ? (u32)mock_shmem_size : 4096;
}


/******************************************************************************
 * Test target code
 ******************************************************************************/
#include "../scsc_dctas.c"

static int scsc_dctas_unittest_init(struct kunit *test)
{
	memset(&dctas, 0, sizeof(dctas));
	mock_shmem_base_ptr = NULL;
	mock_shmem_size = 0;
	return 0;
}

static void scsc_dctas_unittest_exit(struct kunit *test)
{
    if (mock_shmem_base_ptr) {
		kfree(mock_shmem_base_ptr);
		mock_shmem_base_ptr = NULL;
		mock_shmem_size = 0;
		kunit_info(test, "Mock shared memory deallocated.\n");
	}
}

static int test_scsc_dctas_init(struct kunit *test)
{
	scsc_bt_dctas_init();
	KUNIT_EXPECT_TRUE(test, dctas.dctas_initialized);

	KUNIT_EXPECT_NE(test, dctas.cp_base_addr, (void __iomem *)NULL);
	KUNIT_EXPECT_EQ(test, dctas.cp_base_addr, mock_shmem_base_ptr);

	return 0;
}

static void test_scsc_dctas_exit(struct kunit *test)
{
	scsc_bt_dctas_init();
	scsc_bt_dctas_deinit();
	KUNIT_EXPECT_FALSE(test, dctas.dctas_initialized);
}

static void test_scsc_dctas_wpan_on(struct kunit *test)
{
	// Test case 1: dctas is not initialized
	dctas.dctas_initialized = false;
	scsc_bt_dctas_wpan_on();
	// No assertions are done here, since we expect early return

	// Test case 2: dctas is initialized
	scsc_bt_dctas_init();
	scsc_bt_dctas_wpan_on();
	// Add assertions to verify the expected behavior
	KUNIT_EXPECT_FALSE(test, delayed_work_pending(&dctas.wpan_off_average_work));
}

static void test_scsc_dctas_wpan_off(struct kunit *test)
{
	scsc_bt_dctas_init();
	scsc_bt_dctas_wpan_off();
	// Add assertions to verify the expected behavior
	KUNIT_EXPECT_TRUE(test, delayed_work_pending(&dctas.wpan_off_average_work));
}

static void test_scsc_dctas_average_work(struct kunit *test)
{
	scsc_bt_dctas_init();
	KUNIT_ASSERT_NE(test, dctas.cp_base_addr, (void __iomem *)NULL);
	memset(mock_shmem_base_ptr, 0, mock_shmem_size);
	*((u8 *)mock_shmem_base_ptr + OFFSET_WPAN_TEAR_COUNTER) = 0;

	scsc_bt_dctas_average_work(&dctas.wpan_off_average_work.work);
	// Add assertions to verify the expected behavior
	KUNIT_EXPECT_EQ(test, CP_SHMEM_READ_U8(dctas, OFFSET_WPAN_TEAR_COUNTER), 2);

	KUNIT_EXPECT_EQ(test, CP_SHMEM_READ_U8(dctas, OFFSET_WPAN_AVERAGE), DCTAS_AVERAGE_LOW);

	// mock_shmem_base_ptr
	KUNIT_EXPECT_EQ(test, *((u8 *)mock_shmem_base_ptr + OFFSET_WPAN_TEAR_COUNTER), 2);
	KUNIT_EXPECT_EQ(test, *((u8 *)mock_shmem_base_ptr + OFFSET_WPAN_AVERAGE), DCTAS_AVERAGE_LOW);
}

static struct kunit_case scsc_dctas_test_cases[] = {
	KUNIT_CASE(test_scsc_dctas_init),
	KUNIT_CASE(test_scsc_dctas_exit),
	KUNIT_CASE(test_scsc_dctas_wpan_on),
	KUNIT_CASE(test_scsc_dctas_wpan_off),
	KUNIT_CASE(test_scsc_dctas_average_work),
	{}
};

static struct kunit_suite scsc_dctas_test_suite = {
	.name = "scsc_dctas_unittest",
	.init = scsc_dctas_unittest_init,
	.exit = scsc_dctas_unittest_exit,
	.test_cases = scsc_dctas_test_cases,
};

kunit_test_suite(scsc_dctas_test_suite);