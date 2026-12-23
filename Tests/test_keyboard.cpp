// Keyboard : serial protocol with CIA-A (Hardware Reference Manual, "Keyboard")

#include "gtest/gtest.h"
#include "TestEngineCpu.h"

namespace
{
   // CIA-A and the keyboard of a motherboard, clocked by hand (E clock), with the handshake of the computer
   class KeyboardRig
   {
   public:
      KeyboardRig()
      {
         const unsigned char loop[] = { 0x60, 0xFE };     // BRA.S *
         engine_.RunOpcode(loop, sizeof(loop), 1);
         Cia()->Reset();
         Cia()->Out(0xD, 0x88);                          // SP interrupt enabled
         Kbd()->Reset();
      }
      CIA8520* Cia() { return engine_.GetMotherboard()->GetCiaA(); }
      Keyboard* Kbd() { return engine_.GetMotherboard()->GetKeyboard(); }

      void Tick()
      {
         Cia()->Tick();
         Kbd()->Tick();
      }

      // E clocks until a byte is received (SP interrupt), -1 if none
      int WaitByte(int limit)
      {
         for (int i = 1; i <= limit; i++)
         {
            Tick();
            if (Cia()->In(0xD) & 0x08)
               return i;
         }
         return -1;
      }

      // What the keyboard handler of the Kickstart does : read SDR, decode, then pulse KDAT low for 85 us
      unsigned char ReadAndAcknowledge()
      {
         const unsigned char keycode = static_cast<unsigned char>(~Cia()->In(0xC));
         const unsigned char key = static_cast<unsigned char>((keycode >> 1) | (keycode << 7));
         Cia()->Out(0xE, Cia()->In(0xE) | 0x40);
         for (int i = 0; i < 65; i++)
            Tick();
         Cia()->Out(0xE, Cia()->In(0xE) & ~0x40);
         return key;
      }

      // Power-up sequence : synchronisation, then $FD $FE
      void PowerUp()
      {
         ASSERT_GT(WaitByte(2000000), 0);
         ReadAndAcknowledge();
         ASSERT_GT(WaitByte(10000), 0);
         ASSERT_EQ(ReadAndAcknowledge(), Keyboard::POWER_UP_START);
         ASSERT_GT(WaitByte(10000), 0);
         ASSERT_EQ(ReadAndAcknowledge(), Keyboard::POWER_UP_END);
      }

   private:
      TestEngineCpu engine_;
   };
}

// At power-up, the keyboard clocks out a 1 bit every 143 ms until the computer has 8 bits and
// acknowledges : about 8 x 143 ms after the self test
TEST(Keyboard, PowerUpSynchronisation)
{
   KeyboardRig rig;
   const int ticks = rig.WaitByte(2000000);
   ASSERT_GT(ticks, 7 * static_cast<int>(Keyboard::TIMEOUT_TICKS));
   ASSERT_LT(ticks, 9 * static_cast<int>(Keyboard::TIMEOUT_TICKS));
   // Eight 1 bits : the line is low, the CIA reads 0
   ASSERT_EQ(rig.Cia()->In(0xC), 0x00);
   ASSERT_FALSE(rig.Kbd()->IsSynchronised());

   rig.ReadAndAcknowledge();
   rig.Tick();
   ASSERT_TRUE(rig.Kbd()->IsSynchronised());
   ASSERT_GT(rig.WaitByte(10000), 0);
   ASSERT_EQ(rig.ReadAndAcknowledge(), Keyboard::POWER_UP_START);
   ASSERT_GT(rig.WaitByte(10000), 0);
   ASSERT_EQ(rig.ReadAndAcknowledge(), Keyboard::POWER_UP_END);
   // Nothing more
   ASSERT_EQ(rig.WaitByte(300000), -1);
}

// Key codes : bits 6-0 rotated, bit 7 = released. 8 bits of ~60 us
TEST(Keyboard, KeyPressAndRelease)
{
   KeyboardRig rig;
   rig.PowerUp();

   rig.Kbd()->KeyEvent(0x50, true);     // F1
   rig.Kbd()->KeyEvent(0x50, false);
   rig.Kbd()->KeyEvent(0x45, true);     // ESC

   // Pause after the last handshake, then 8 bits
   const int ticks = rig.WaitByte(10000);
   ASSERT_GE(ticks, static_cast<int>(Keyboard::GAP_TICKS + 7 * Keyboard::BIT_TICKS));
   ASSERT_LE(ticks, static_cast<int>(Keyboard::GAP_TICKS + 8 * Keyboard::BIT_TICKS));
   ASSERT_EQ(rig.ReadAndAcknowledge(), 0x50);
   ASSERT_GT(rig.WaitByte(10000), 0);
   ASSERT_EQ(rig.ReadAndAcknowledge(), 0xD0);
   ASSERT_GT(rig.WaitByte(10000), 0);
   ASSERT_EQ(rig.ReadAndAcknowledge(), 0x45);
}

// The next code waits for the handshake
TEST(Keyboard, WaitsForHandshake)
{
   KeyboardRig rig;
   rig.PowerUp();
   rig.Kbd()->KeyEvent(0x20, true);
   rig.Kbd()->KeyEvent(0x21, true);
   ASSERT_GT(rig.WaitByte(10000), 0);
   // No handshake : nothing within 143 ms
   ASSERT_EQ(rig.WaitByte(Keyboard::TIMEOUT_TICKS - 100), -1);
   ASSERT_EQ(rig.Kbd()->GetQueueSize(), 1u);
}

// Without handshake : out of sync, 1 bits every 143 ms, then "lost sync" ($F9) and the code again
TEST(Keyboard, LostSync)
{
   KeyboardRig rig;
   rig.PowerUp();
   rig.Kbd()->KeyEvent(0x33, true);
   ASSERT_GT(rig.WaitByte(10000), 0);
   rig.Cia()->In(0xC);                  // Read, no handshake

   // Synchronisation : the computer gets 8 bits (0x00 at the CIA) and acknowledges
   const int ticks = rig.WaitByte(2000000);
   ASSERT_GT(ticks, 8 * static_cast<int>(Keyboard::TIMEOUT_TICKS));
   ASSERT_EQ(rig.Cia()->In(0xC), 0x00);
   rig.ReadAndAcknowledge();

   ASSERT_GT(rig.WaitByte(10000), 0);
   ASSERT_EQ(rig.ReadAndAcknowledge(), Keyboard::LOST_SYNC);
   ASSERT_GT(rig.WaitByte(10000), 0);
   ASSERT_EQ(rig.ReadAndAcknowledge(), 0x33);
}

// SDR keeps the previous byte while the next one is shifted in
TEST(Keyboard, SdrLoadedAfterEightBits)
{
   KeyboardRig rig;
   rig.PowerUp();
   const unsigned char previous = rig.Cia()->In(0xC);
   rig.Kbd()->KeyEvent(0x00, true);     // Raw 0x00 : all bits 0, line high
   for (int i = 0; i < 4 * static_cast<int>(Keyboard::BIT_TICKS); i++)
      rig.Tick();
   ASSERT_EQ(rig.Cia()->In(0xC), previous);
   ASSERT_GT(rig.WaitByte(10000), 0);
   ASSERT_EQ(rig.Cia()->In(0xC), 0xFF);
}

// Output mode : SDR is shifted out at half the timer A underflow rate, SP interrupt after 8 bits
TEST(Cia, SerialOutput)
{
   KeyboardRig rig;
   CIA8520* cia = rig.Cia();
   cia->Out(4, 9);                      // Timer A : period 10
   cia->Out(5, 0);
   cia->Out(0xE, 0x51);                 // SPMODE output, LOAD, START (continuous)
   cia->In(0xD);
   cia->Out(0xC, 0xA5);
   int ticks = 0;
   while (ticks < 1000)
   {
      cia->Tick();
      ticks++;
      if (cia->In(0xD) & 0x08)
         break;
   }
   ASSERT_EQ(ticks, 16 * 10);
}
