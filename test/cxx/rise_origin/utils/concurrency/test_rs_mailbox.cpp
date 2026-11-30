#include <gtest/gtest.h>

#include <memory>
#include <thread>
#include <vector>

#include "rise_origin/utils/concurrency/rs_mailbox.h"

using namespace rise;

/*****************************************************************
 * Test Summary:
 *
 * RS_Mailbox keeps the values any thread posts, in the order they
 * arrive, until a thread takes them. A closed mailbox refuses
 * later posts and lets a waiting thread leave.
 *
 * - Post and Take
 *   Values come out in the order they went in
 *
 * - Wait
 *   A waiting thread is woken by a post and by a close
 *
 * - Close
 *   A closed mailbox refuses posts and still hands out what it held
 *
 * - Several Posting Threads
 *   No value is lost and each thread's values keep their order
 *****************************************************************/

/*****************************************************************
 * Test cases for RS_Mailbox post and take
 *
 * Test cases:
 * 1. takeAll on an empty mailbox returns nothing.
 * 2. takeAll returns the posted values oldest first and empties the mailbox.
 * 3. waitAndTakeFirst takes one value at a time, oldest first.
 * 4. A value that can only be moved goes through.
 *****************************************************************/

TEST(RS_MailboxTest, TakeAllOnEmpty) {
    RS_Mailbox<int> mailbox;
    EXPECT_TRUE(mailbox.takeAll().empty());
}

TEST(RS_MailboxTest, TakeAllKeepsOrder) {
    RS_Mailbox<int> mailbox;
    for (int i = 0; i < 5; ++i) EXPECT_TRUE(mailbox.post(i));

    std::vector<int> values = mailbox.takeAll();
    EXPECT_EQ(values, (std::vector<int>{0, 1, 2, 3, 4}));
    EXPECT_TRUE(mailbox.takeAll().empty());
}

TEST(RS_MailboxTest, WaitAndTakeFirstKeepsOrder) {
    RS_Mailbox<int> mailbox;
    for (int i = 0; i < 3; ++i) EXPECT_TRUE(mailbox.post(i));

    int value = -1;
    for (int i = 0; i < 3; ++i) {
        EXPECT_TRUE(mailbox.waitAndTakeFirst(value));
        EXPECT_EQ(value, i);
    }
    EXPECT_TRUE(mailbox.takeAll().empty());
}

TEST(RS_MailboxTest, MoveOnlyValue) {
    RS_Mailbox<std::unique_ptr<int>> mailbox;
    EXPECT_TRUE(mailbox.post(std::make_unique<int>(7)));

    std::unique_ptr<int> value;
    EXPECT_TRUE(mailbox.waitAndTakeFirst(value));
    ASSERT_NE(value, nullptr);
    EXPECT_EQ(*value, 7);
}

/*****************************************************************
 * Test cases for RS_Mailbox wait
 *
 * Test cases:
 * 1. A thread waiting on an empty mailbox takes the value posted after it started.
 * 2. A thread waiting on an empty mailbox leaves with false once the mailbox is closed.
 *****************************************************************/

TEST(RS_MailboxTest, WaitIsWokenByPost) {
    RS_Mailbox<int> mailbox;
    int value = -1;
    bool is_taken = false;

    std::thread taker([&mailbox, &value, &is_taken]() {
        is_taken = mailbox.waitAndTakeFirst(value);
    });
    EXPECT_TRUE(mailbox.post(42));
    taker.join();

    EXPECT_TRUE(is_taken);
    EXPECT_EQ(value, 42);
}

TEST(RS_MailboxTest, WaitIsWokenByClose) {
    RS_Mailbox<int> mailbox;
    int value = -1;
    bool is_taken = true;

    std::thread taker([&mailbox, &value, &is_taken]() {
        is_taken = mailbox.waitAndTakeFirst(value);
    });
    mailbox.close();
    taker.join();

    EXPECT_FALSE(is_taken);
    EXPECT_EQ(value, -1);
}

/*****************************************************************
 * Test cases for RS_Mailbox close
 *
 * Test cases:
 * 1. A closed mailbox refuses a post.
 * 2. A closed mailbox still hands out the values it held, then answers false.
 *****************************************************************/

TEST(RS_MailboxTest, ClosedRefusesPost) {
    RS_Mailbox<int> mailbox;
    mailbox.close();
    EXPECT_FALSE(mailbox.post(1));
    EXPECT_TRUE(mailbox.takeAll().empty());
}

TEST(RS_MailboxTest, ClosedHandsOutHeldValues) {
    RS_Mailbox<int> mailbox;
    EXPECT_TRUE(mailbox.post(1));
    EXPECT_TRUE(mailbox.post(2));
    mailbox.close();

    int value = -1;
    EXPECT_TRUE(mailbox.waitAndTakeFirst(value));
    EXPECT_EQ(value, 1);
    EXPECT_TRUE(mailbox.waitAndTakeFirst(value));
    EXPECT_EQ(value, 2);
    EXPECT_FALSE(mailbox.waitAndTakeFirst(value));
}

/*****************************************************************
 * Test cases for RS_Mailbox with several posting threads
 *
 * Test cases:
 * 1. Every value of every posting thread arrives, and the values of one thread keep their order.
 *****************************************************************/

TEST(RS_MailboxTest, SeveralPostingThreads) {
    const int thread_num = 8;
    const int value_num = 1000;
    RS_Mailbox<std::pair<int, int>> mailbox;

    std::vector<std::thread> posters;
    for (int thread_index = 0; thread_index < thread_num; ++thread_index) {
        posters.emplace_back([&mailbox, thread_index, value_num]() {
            for (int i = 0; i < value_num; ++i) mailbox.post({thread_index, i});
        });
    }

    std::vector<int> next_values(thread_num, 0);
    int taken_num = 0;
    std::pair<int, int> value;
    while (taken_num < thread_num * value_num) {
        ASSERT_TRUE(mailbox.waitAndTakeFirst(value));
        EXPECT_EQ(value.second, next_values[value.first]);
        ++next_values[value.first];
        ++taken_num;
    }
    for (std::thread& poster : posters) poster.join();

    for (int next_value : next_values) EXPECT_EQ(next_value, value_num);
    EXPECT_TRUE(mailbox.takeAll().empty());
}
