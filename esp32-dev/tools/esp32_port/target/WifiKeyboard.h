#pragma once
// Device-side keyboard mapping, shared with the HMI contract generation.
// Only key IDs enter the device; passwords are never returned over UART.
#include <string_view>
#include <cstdint>
namespace gaggia::target {
inline constexpr std::string_view WifiAlphaKeys="abcdefghijklmnopqrstuvwxyz0123456789";
inline constexpr std::string_view WifiSymbolKeys="!\"#$%&'()*+,-./:;<=>?@[\\]^_`{|}~0123";
static_assert(WifiAlphaKeys.size()==36&&WifiSymbolKeys.size()==36);
inline constexpr char wifiKeyboardKey(uint8_t component,bool upper,bool symbols){
    if(component==46)return ' ';
    if(component<10||component>45)return 0;
    char c=(symbols?WifiSymbolKeys:WifiAlphaKeys)[component-10];
    return upper&&!symbols&&c>='a'&&c<='z'?char(c-'a'+'A'):c;
}
}
