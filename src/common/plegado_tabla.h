#pragma once
#include <cstdint>
namespace ventrik {
struct LetraParecida {
  std::uint16_t codigo;
  char letra;
};
constexpr LetraParecida kLetrasParecidas[] = {
    {0x0391, 'A'}, {0x0392, 'B'}, {0x0395, 'E'}, {0x0396, 'Z'}, {0x0397, 'H'}, {0x0399, 'I'},
    {0x039A, 'K'}, {0x039C, 'M'}, {0x039D, 'N'}, {0x039F, 'O'}, {0x03A1, 'P'}, {0x03A4, 'T'},
    {0x03A5, 'Y'}, {0x03A7, 'X'}, {0x0405, 'S'}, {0x0406, 'I'}, {0x0408, 'J'}, {0x0410, 'A'},
    {0x0412, 'B'}, {0x0415, 'E'}, {0x0417, '3'}, {0x041A, 'K'}, {0x041C, 'M'}, {0x041D, 'H'},
    {0x041E, 'O'}, {0x0420, 'P'}, {0x0421, 'C'}, {0x0422, 'T'}, {0x0423, 'Y'}, {0x0425, 'X'},
    {0x04AE, 'Y'}, {0x04BA, 'H'}, {0x04C0, 'I'}, {0x051A, 'Q'}, {0x051C, 'W'}, {0x2102, 'C'},
    {0x210A, 'G'}, {0x210B, 'H'}, {0x210C, 'H'}, {0x210D, 'H'}, {0x210E, 'H'}, {0x2110, 'I'},
    {0x2111, 'I'}, {0x2112, 'L'}, {0x2115, 'N'}, {0x2119, 'P'}, {0x211A, 'Q'}, {0x211B, 'R'},
    {0x211C, 'R'}, {0x211D, 'R'}, {0x2124, 'Z'}, {0x2128, 'Z'}, {0x212C, 'B'}, {0x212D, 'C'},
    {0x212F, 'E'}, {0x2130, 'E'}, {0x2131, 'F'}, {0x2133, 'M'}, {0x2134, 'O'}};
constexpr char kNumerosParecidos[] = {'O', 'I', '2', 'E', 'A', 'S', '6', 'T', 'B', '9'};
constexpr std::uint32_t kPrimeraLetraMatematica = 0x1D400;
constexpr std::uint32_t kUltimaLetraMatematica = 0x1D6A3;
constexpr std::uint32_t kPrimerNumeroMatematico = 0x1D7CE;
constexpr std::uint32_t kUltimoNumeroMatematico = 0x1D7FF;
}
