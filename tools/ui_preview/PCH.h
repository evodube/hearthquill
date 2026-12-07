#pragma once
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstring>
#include <deque>
#include <fstream>
#include <functional>
#include <memory>
#include <mutex>
#include <map>
#include <set>
#include <string>
#include <vector>
#include <cmath>
#include <tuple>
#include <format>
#include <array>
#include <cstdint>
struct IUnknownS { unsigned long Release() { return 0; } unsigned long AddRef(){return 0;} };
struct ID3D11ShaderResourceView : IUnknownS {};
struct ID3D11Device : IUnknownS {}; struct ID3D11DeviceContext : IUnknownS {}; struct IDXGISwapChain : IUnknownS {};
struct ID3D11Texture2D : IUnknownS {}; struct ID3D11RenderTargetView : IUnknownS {};
namespace logger { template<class... A> void warn(A&&...){} template<class... A> void info(A&&...){} template<class... A> void error(A&&...){} }
namespace spdlog { template<class... A> void warn(A&&...){} template<class... A> void info(A&&...){} }
namespace SKSE { struct TI { void AddTask(std::function<void()> f){ f(); } }; inline TI* GetTaskInterface(){ static TI t; return &t; } }
struct EXCEPTION_POINTERS;
namespace RE { using FormID = std::uint32_t; struct TESObjectBOOK; struct BGSKeyword; template<class T> struct NiPointer { T* p; }; }

