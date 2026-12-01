// Testes da formatação do HUD (não precisam de contexto OpenGL).
#include <limits>
#include <string>

#include "HudText.h"
#include "TestCheck.h"

namespace {

void TestFormatTimer()
{
    CHECK(hud::FormatTimer(0.0f) == "00:00.00");
    CHECK(hud::FormatTimer(1.5f) == "00:01.50");
    CHECK(hud::FormatTimer(0.05f) == "00:00.05");
    CHECK(hud::FormatTimer(59.999f) == "00:59.99");   // trunca, não vira 01:00.00
    CHECK(hud::FormatTimer(60.0f) == "01:00.00");
    CHECK(hud::FormatTimer(125.25f) == "02:05.25");
    CHECK(hud::FormatTimer(978.0f) == "16:18.00");
    CHECK(hud::FormatTimer(5999.99f) == "99:59.99");
    CHECK(hud::FormatTimer(1e9f) == "99:59.99");      // satura
    CHECK(hud::FormatTimer(-3.0f) == "00:00.00");
    CHECK(hud::FormatTimer(std::numeric_limits<float>::quiet_NaN()) == "00:00.00");
    CHECK(hud::FormatTimer(std::numeric_limits<float>::infinity()) == "00:00.00");
    // Largura fixa: o cronômetro não "pula" na tela
    for (float s = 0.0f; s < 4000.0f; s += 7.31f) CHECK(hud::FormatTimer(s).size() == 8);
}

} // namespace

int main()
{
    TestFormatTimer();
    return TestSummary("HudTextTest");
}
