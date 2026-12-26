// Keyboard shown on screen : keys of the A500 and moves with a game controller

#include <set>

#include "gtest/gtest.h"
#include "KeyboardLayout.h"

using namespace KeyboardLayout;

namespace
{
   int Move(int code, Direction direction)
   {
      const int index = Find(code);
      float x = GetKey(index).x + GetKey(index).width / 2;
      return GetKey(Next(index, direction, x)).code;
   }
}

// Every key of the matrix of a US keyboard : $00 - $67, without the holes and the two international keys ($2B, $30)
TEST(KeyboardLayout, EveryKeyOnce)
{
   std::set<int> codes;
   for (int i = 0; i < GetKeyCount(); i++)
   {
      const Key& key = GetKey(i);
      EXPECT_TRUE(codes.insert(key.code).second) << "code " << int(key.code);
      EXPECT_LE(key.x + key.width, WIDTH);
      EXPECT_LE(key.y + key.height, HEIGHT);
   }
   const std::set<int> missing = { 0x0E, 0x1C, 0x2B, 0x2C, 0x30, 0x3B, 0x47, 0x48, 0x49, 0x4B };
   for (int code = 0; code <= 0x67; code++)
      EXPECT_EQ(codes.count(code), missing.count(code) ? 0u : 1u) << "code " << code;
}

TEST(KeyboardLayout, KeysDoNotOverlap)
{
   for (int i = 0; i < GetKeyCount(); i++)
   {
      for (int j = i + 1; j < GetKeyCount(); j++)
      {
         const Key& a = GetKey(i);
         const Key& b = GetKey(j);
         EXPECT_FALSE(a.x < b.x + b.width && b.x < a.x + a.width && a.y < b.y + b.height && b.y < a.y + a.height)
            << GetName(i) << " / " << GetName(j);
      }
   }
}

TEST(KeyboardLayout, Moves)
{
   EXPECT_EQ(Move(0x10, RIGHT), 0x11);    // Q -> W
   EXPECT_EQ(Move(0x10, LEFT), 0x42);     // Q -> Tab
   EXPECT_EQ(Move(0x24, UP), 0x14);       // G -> T
   EXPECT_EQ(Move(0x35, DOWN), 0x40);     // B -> Space
   EXPECT_EQ(Move(0x59, RIGHT), 0x45);    // F10 -> Esc : other side
   EXPECT_EQ(Move(0x40, DOWN), 0x54);     // Space -> F5 : top row
   EXPECT_EQ(Move(0x2A, RIGHT), 0x44);    // ' -> Return, that starts one row above
}

TEST(KeyboardLayout, VerticalMovesKeepTheColumn)
{
   int index = Find(0x37);                // M, above the end of the space bar
   float x = GetKey(index).x + GetKey(index).width / 2;
   index = Next(index, DOWN, x);
   EXPECT_EQ(GetKey(index).code, 0x40);
   EXPECT_EQ(GetKey(Next(index, UP, x)).code, 0x37);
}

// No key out of reach
TEST(KeyboardLayout, EveryKeyCanBeReached)
{
   std::set<int> reached = { Find(0x40) };
   std::set<int> todo = reached;
   while (!todo.empty())
   {
      const int index = *todo.begin();
      todo.erase(todo.begin());
      for (Direction direction : { UP, DOWN, LEFT, RIGHT })
      {
         float x = GetKey(index).x + GetKey(index).width / 2;
         const int next = Next(index, direction, x);
         if (reached.insert(next).second)
            todo.insert(next);
      }
   }
   EXPECT_EQ(static_cast<int>(reached.size()), GetKeyCount());
}
