#pragma once
#include <cassert>
#include <cmath>
#include <cstdio>
#define TEST_ASSERT_EQUAL(a,b) assert((a)==(b))
#define TEST_ASSERT_EQUAL_FLOAT(a,b) assert(std::fabs((a)-(b))<0.0001f)
#define TEST_ASSERT_FALSE(a) assert(!(a))
#define RUN_TEST(fn) do { fn(); std::puts("PASS: " #fn); } while(0)
#define TEST_ASSERT_TRUE(a) assert((a))
