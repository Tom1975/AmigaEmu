// Controller ports : POT lines (right / middle mouse buttons, second fire button)

#include "gtest/gtest.h"
#include "TestEngineCpu.h"

// Lines as input : pulled up, a pressed button pulls its line low
TEST(Ports, PotButtons)
{
   TestEngineCpu engine;
   Bus* bus = engine.GetMotherboard()->GetBus();
   bus->SetPotGo(0);
   EXPECT_EQ(bus->GetPotGoR(), 0x5500);

   engine.GetHardware()->pot_button_[0][1] = true;    // Right mouse button : DATLY
   EXPECT_EQ(bus->GetPotGoR(), 0x5100);
   engine.GetHardware()->pot_button_[0][1] = false;
   engine.GetHardware()->pot_button_[1][0] = true;    // Port 2, pin 5 : DATRX
   EXPECT_EQ(bus->GetPotGoR(), 0x4500);
}

// Lines as output : the value written in POTGO is read back
TEST(Ports, PotOutput)
{
   TestEngineCpu engine;
   Bus* bus = engine.GetMotherboard()->GetBus();
   bus->SetPotGo(0x0A00);           // OUTLY, OUTLX : driven low
   EXPECT_EQ(bus->GetPotGoR(), 0x5000);
   bus->SetPotGo(0x0F00);           // Driven high
   EXPECT_EQ(bus->GetPotGoR(), 0x5500);
   engine.GetHardware()->pot_button_[0][1] = true;
   EXPECT_EQ(bus->GetPotGoR(), 0x5100);
}
