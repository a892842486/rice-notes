// reading text out of a picture with the recogniser built into Windows (offline). see ocr.cpp
#pragma once
#include <cstdint>
#include <string>
#include <vector>

// px: top-down BGRA. false = no recogniser installed, or it failed. call from a worker thread only
bool OcrText(std::vector<uint32_t> px, int w, int h, std::wstring& out);
int OcrLongestSide(); // larger pictures must be shrunk first
