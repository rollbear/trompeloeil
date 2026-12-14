/*
 * Trompeloeil C++ mocking framework
 *
 * Copyright (C) Björn Fahller
 *
 *  Use, modification and distribution is subject to the
 *  Boost Software License, Version 1.0. (See accompanying
 *  file LICENSE_1_0.txt or copy atl
 *  http://www.boost.org/LICENSE_1_0.txt)
 *
 * Project home: https://github.com/rollbear/trompeloeil
 */

#ifdef __cpp_impl_coroutine

#include <trompeloeil/mock.hpp>
#include <trompeloeil/coro.hpp>

#if defined(CATCH2_VERSION) && CATCH2_VERSION == 3
#include <catch2/catch_test_macros.hpp>
#else
#include <catch2/catch.hpp>
#endif
#include "micro_coro.hpp"
#include "test_reporter.hpp"
#include <optional>
#include <stdexcept>
#include <string>

#include <version>
#ifdef __cpp_lib_generator
#include <generator>
#endif

using trompeloeil::_;

namespace {
  using iptr = std::unique_ptr<int>;

  std::string long_string(char c)
  {
    return std::string(64, c);
  }

  struct co_mock {
    MAKE_MOCK0 (intret, coro::task<int>());
    MAKE_MOCK0 (voidret, coro::task<void>());
    MAKE_MOCK1 (unique, coro::task<iptr>(iptr));
    MAKE_MOCK0 (gen, coro::generator<int>());

    MAKE_MOCK0(free_intret, coro::co_await_task<int>());
    MAKE_MOCK0(free_voidret, coro::co_await_task<void>());
    MAKE_MOCK1(free_unique, coro::co_await_task<iptr>(iptr));

    MAKE_MOCK2(lazy_ref, coro::lazy_task<std::string>(std::string&, std::string&&));
    MAKE_MOCK1(lazy_str, coro::lazy_task<std::string>(std::string));
    MAKE_MOCK1(lazy_void, coro::lazy_task<void>(std::string));
    MAKE_MOCK0(lazy_str0, coro::lazy_task<std::string>());
    MAKE_MOCK1(str, coro::task<std::string>(std::string));

#ifdef __cpp_lib_generator
    MAKE_MOCK0 (stdgen, std::generator<int>());
#endif // __cpp_lib_generator
  };
}

TEST_CASE_METHOD(
    Fixture,
    "A CO_RETURNed value is obtained from co_await",
    "[coro]")
{
  co_mock m;
  REQUIRE_CALL(m, intret()).CO_RETURN(3);

  int x = 0;
   std::invoke([&]()->coro::task<void>{ x = co_await m.intret();});

  REQUIRE(x == 3);

  REQUIRE(reports.empty());
}

TEST_CASE_METHOD(
    Fixture,
    "The coroutine can be executed after the expectation has been retired",
    "[coro]")
{
  co_mock m;
  std::optional<coro::task<int>> t;
  {
    REQUIRE_CALL(m, intret()).CO_RETURN(3);
    t.emplace(m.intret());
  }

  int x = 0;
  std::invoke([&]()->coro::task<void>{ x = co_await *t;});

  REQUIRE(x == 3);
  REQUIRE(reports.empty());
}

TEST_CASE_METHOD(
    Fixture,
    "A void co_routine is CO_RETURNed",
    "[coro]")
{
  co_mock m;
  REQUIRE_CALL(m, voidret()).CO_RETURN();

  int x = 0;
  std::invoke([&]()->coro::task<void>{ co_await m.voidret(); x = 3;});

  REQUIRE(x == 3);
  REQUIRE(reports.empty());
}

TEST_CASE_METHOD(
    Fixture,
    "If the CO_RETURN expression throws, the exception is thrown from co_await",
    "[coro]")
{
  co_mock m;
  std::optional<coro::task<int>> t;
  {
    REQUIRE_CALL(m, intret()).CO_RETURN(false ? 0 : throw "foo");
    t.emplace(m.intret());
  }
  int x = 0;
  std::invoke([&]()->coro::task<void>{
    REQUIRE_THROWS(co_await *t);
    x = 1;
  });
  REQUIRE(x == 1);
  REQUIRE(reports.empty());
}

TEST_CASE_METHOD(
    Fixture,
    "Exception from CO_THROW is thrown from co_await",
    "[coro]")
{
  co_mock m;
  REQUIRE_CALL(m, intret()).CO_THROW("foo");
  auto p = m.intret();
  int x = 0;
  std::invoke([&]()->coro::task<void>{
    REQUIRE_THROWS(co_await p);
    x = 1;
  });
  REQUIRE(x == 1);
  REQUIRE(reports.empty());
}

TEST_CASE_METHOD(
    Fixture,
    "A move-only type can be CO_RETURNed from the argument",
    "[coro]")
{
  co_mock m;
  REQUIRE_CALL(m, unique(_)).CO_RETURN(std::move(_1));
  auto p = m.unique(std::make_unique<int>(3));
  iptr x;
  std::invoke([&]() -> coro::task<void> { x = co_await p; });
  REQUIRE(x);
  REQUIRE(*x == 3);
  REQUIRE(reports.empty());
}

TEST_CASE_METHOD(
    Fixture,
    "SIDE_EFFECT runs on the call to co-routine function, not when the coro runs",
    "[coro]")
{
  co_mock m;
  int x = 0;
  int y = 0;
  REQUIRE_CALL(m, intret()).LR_SIDE_EFFECT(x=1).CO_RETURN(5);
  auto p = m.intret();
  REQUIRE(x == 1);
  REQUIRE(y == 0);
  x = 0;
  std::invoke([&]() -> coro::task<void> { y = co_await p;});
  REQUIRE(x == 0);
  REQUIRE(y == 5);
  REQUIRE(reports.empty());
}

TEST_CASE_METHOD(
    Fixture,
    "CO_YIELDed values are co_await:ed in order with CO_RETURN last",
    "[coro]")
{
  co_mock m;
  REQUIRE_CALL(m, intret()).CO_YIELD(1).CO_YIELD(2).CO_RETURN(0);
  auto p = m.intret();
  int v = 0;
  std::invoke([&]() -> coro::task<void> { v = co_await p;});
  REQUIRE(v == 1);
  std::invoke([&]() -> coro::task<void> { v = co_await p;});
  REQUIRE(v == 2);
  std::invoke([&]() -> coro::task<void> { v = co_await p;});
  REQUIRE(v == 0);
  REQUIRE(reports.empty());
}

TEST_CASE_METHOD(
    Fixture,
    "Empty CO_RETURN can end a generator with yield and return_void",
    "[coro]")
{
    co_mock m;
    REQUIRE_CALL(m, gen())
      .CO_YIELD(5)
      .CO_YIELD(8)
      .CO_YIELD(3)
      .CO_RETURN();
    auto p = m.gen();
    int v = 0;
    std::invoke([&]() -> coro::task<void> { v = co_await p;});
    REQUIRE(v == 5);
    std::invoke([&]() -> coro::task<void> { v = co_await p;});
    REQUIRE(v == 8);
    std::invoke([&]() -> coro::task<void> { v = co_await p;});
    REQUIRE(v == 3);
    REQUIRE(reports.empty());
}

TEST_CASE_METHOD(
    Fixture,
    "A CO_RETURNed value is obtained from co_await with a free operator co_await",
    "[coro]")
{
  co_mock m;
  REQUIRE_CALL(m, free_intret()).CO_RETURN(3);

  int x = 0;
  std::invoke([&]() -> coro::task<void>
              { x = co_await m.free_intret(); });

  REQUIRE(x == 3);
  REQUIRE(reports.empty());
}

TEST_CASE_METHOD(
    Fixture,
    "A void co_routine is CO_RETURNed with a free operator co_await",
    "[coro]")
{
  co_mock m;
  REQUIRE_CALL(m, free_voidret()).CO_RETURN();

  int x = 0;
  std::invoke([&]() -> coro::task<void>
              { co_await m.free_voidret(); x = 3; });

  REQUIRE(x == 3);
  REQUIRE(reports.empty());
}

TEST_CASE_METHOD(
    Fixture,
    "A move-only type can be CO_RETURNed with a free operator co_await",
    "[coro]")
{
  co_mock m;
  REQUIRE_CALL(m, free_unique(_)).CO_RETURN(std::move(_1));
  auto p = m.free_unique(std::make_unique<int>(3));
  iptr x;
  std::invoke([&]() -> coro::task<void>
              { x = co_await p; });
  REQUIRE(x);
  REQUIRE(*x == 3);
  REQUIRE(reports.empty());
}

TEST_CASE_METHOD(
    Fixture,
    "Exception from CO_THROW is thrown from co_await with a free operator co_await",
    "[coro]")
{
  co_mock m;
  REQUIRE_CALL(m, free_intret()).CO_THROW("foo");
  auto p = m.free_intret();
  int x = 0;
  std::invoke([&]() -> coro::task<void>
              {
    REQUIRE_THROWS(co_await p);
    x = 1; });
  REQUIRE(x == 1);
  REQUIRE(reports.empty());
}

TEST_CASE_METHOD(
    Fixture,
    "CO_YIELDed values are co_await:ed in order with CO_RETURN last with a free operator co_await",
    "[coro]")
{
  co_mock m;
  REQUIRE_CALL(m, free_intret()).CO_YIELD(1).CO_YIELD(2).CO_RETURN(0);
  auto p = m.free_intret();
  int v = 0;
  std::invoke([&]() -> coro::task<void>
              { v = co_await p; });
  REQUIRE(v == 1);
  std::invoke([&]() -> coro::task<void>
              { v = co_await p; });
  REQUIRE(v == 2);
  std::invoke([&]() -> coro::task<void>
              { v = co_await p; });
  REQUIRE(v == 0);
  REQUIRE(reports.empty());
}

TEST_CASE_METHOD(
  Fixture,
  "A lazy coroutine refers to the caller's objects for reference parameters",
  "[coro]")
{
  co_mock m;
  auto lref = long_string('a');
  auto rref = long_string('b');
  auto t = std::invoke([&] {
    REQUIRE_CALL(m, lazy_ref(_, _)).CO_RETURN((_1 += "!") + _2);

    return m.lazy_ref(lref, std::move(rref));
  });
  REQUIRE(lref == long_string('a'));
  std::string s;
  std::invoke([&]() -> coro::task<void> { s = co_await t; });
  REQUIRE(s == long_string('a') + "!" + long_string('b'));
  REQUIRE(lref == long_string('a') + "!");
  REQUIRE(rref == long_string('b'));
  REQUIRE(reports.empty());
}

TEST_CASE_METHOD(
  Fixture,
  "Exception from CO_THROW is thrown from co_await of a lazy coroutine",
  "[coro]")
{
  co_mock m;
  auto t = std::invoke([&] {
    REQUIRE_CALL(m, lazy_str(_)).CO_THROW(std::runtime_error(_1));

    return m.lazy_str(long_string('a'));
  });
  std::string what;
  std::invoke([&]() -> coro::task<void> {
    try {
      co_await t;
    }
    catch (const std::runtime_error& e) {
      what = e.what();
    }
  });
  REQUIRE(what == long_string('a'));
  REQUIRE(reports.empty());
}

TEST_CASE_METHOD(
  Fixture,
  "A lazy coroutine can CO_RETURN a value computed from a parameter",
  "[coro]")
{
  co_mock m;
  auto t = std::invoke([&] {
    REQUIRE_CALL(m, lazy_str(_)).CO_RETURN(_1 + "!");

    return m.lazy_str(long_string('a'));
  });
  std::string s;
  std::invoke([&]() -> coro::task<void> { s = co_await t; });
  REQUIRE(s == long_string('a') + "!");
  REQUIRE(reports.empty());
}

TEST_CASE_METHOD(
  Fixture,
  "A lazy void coroutine with a parameter can CO_RETURN",
  "[coro]")
{
  co_mock m;
  auto t = std::invoke([&]{
    REQUIRE_CALL(m, lazy_void(_)).CO_RETURN();

    return m.lazy_void(long_string('a'));
  });
  int x = 0;
  std::invoke([&]() -> coro::task<void> { co_await t; x = 1; });
  REQUIRE(x == 1);
  REQUIRE(reports.empty());
}

TEST_CASE_METHOD(
  Fixture,
  "CO_YIELD and CO_RETURN can use a parameter after the mock function has returned",
  "[coro]")
{
  co_mock m;
  auto t = std::invoke([&] {
    REQUIRE_CALL(m, str(_))
    .CO_YIELD(_1)
    .CO_RETURN(_1 + "!");
    return m.str(long_string('a'));
  });
  std::string s;
  std::invoke([&]() -> coro::task<void> { s = co_await t; });
  REQUIRE(s == long_string('a'));
  std::invoke([&]() -> coro::task<void> { s = co_await t; });
  REQUIRE(s == long_string('a') + "!");
  REQUIRE(reports.empty());
}

TEST_CASE_METHOD(
  Fixture,
  "A lazy coroutine can be executed after the expectation has been retired",
  "[coro]")
{
  co_mock m;
  auto t = std::invoke([&]{
    auto v = long_string('a');
    REQUIRE_CALL(m, lazy_str0()).CO_RETURN(v);
    return m.lazy_str0();
  });
  std::string s;
  std::invoke([&]() -> coro::task<void> { s = co_await t; });
  REQUIRE(s == long_string('a'));
  REQUIRE(reports.empty());
}

TEST_CASE_METHOD(
  Fixture,
  "CO_YIELDed values can be obtained after the expectation has been retired",
  "[coro]")
{
  co_mock m;
  std::optional<coro::task<std::string>> t;
  {
    REQUIRE_CALL(m, str(_))
      .CO_YIELD(long_string('b'))
      .CO_YIELD(long_string('c'))
      .CO_RETURN(long_string('d'));
    t.emplace(m.str(long_string('a')));
  }
  std::string s;
  std::invoke([&]() -> coro::task<void> { s = co_await *t; });
  REQUIRE(s == long_string('b'));
  std::invoke([&]() -> coro::task<void> { s = co_await *t; });
  REQUIRE(s == long_string('c'));
  std::invoke([&]() -> coro::task<void> { s = co_await *t; });
  REQUIRE(s == long_string('d'));
  REQUIRE(reports.empty());
}

#ifdef __cpp_lib_generator
TEST_CASE_METHOD(
  Fixture,
  "CO_YIELD with std::generator",
  "[coro]")
{
  co_mock m;
  REQUIRE_CALL(m, stdgen())
      .CO_YIELD(5)
      .CO_YIELD(8)
      .CO_YIELD(3)
      .CO_YIELD(0)
      .CO_RETURN();

  auto gen = m.stdgen();

  SECTION("as iterator")
  {
    auto it = std::ranges::begin(gen);
    REQUIRE(*it == 5);
    ++it;
    REQUIRE(it != std::ranges::end(gen));
    REQUIRE(*it == 8);
    ++it;
    REQUIRE(it != std::ranges::end(gen));
    REQUIRE(*it == 3);
    ++it;
    REQUIRE(it != std::ranges::end(gen));
    REQUIRE(*it == 0);
    ++it;
    REQUIRE(it == std::ranges::end(gen));
  }

  SECTION("as range")
  {
    REQUIRE(std::ranges::equal(gen, std::array{5, 8, 3, 0}));
  }

  REQUIRE(reports.empty());
}
#endif // __cpp_lib_generator
#endif
