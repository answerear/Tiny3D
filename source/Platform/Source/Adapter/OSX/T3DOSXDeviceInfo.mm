/*******************************************************************************
 * This file is part of Tiny3D (Tiny 3D Graphic Rendering Engine)
 * Copyright (C) 2015-2017  Answer Wong
 * For latest info, see https://github.com/asnwerear/Tiny3D
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 ******************************************************************************/

#include "Adapter/OSX/T3DOSXDeviceInfo.h"
#include "Adapter/T3DFactoryInterface.h"
#include <sys/types.h>
#include <sys/sysctl.h>
#include <mach/machine.h>
#include <sstream>

#include <CoreGraphics/CoreGraphics.h>
#import <Foundation/Foundation.h>
#import <IOKit/IOKitLib.h>

namespace Tiny3D
{
    OSXDeviceInfo::OSXDeviceInfo()
		: mOSVersion()
        , mSWVersion()
        , mHWVersion()
        , mCPUType()
		, mCPUCores(0)
		, mSystemRAM(0)
        , mScreenWidth(0)
        , mScreenHeight(0)
        , mScreenDPI(0.0f)
    {
        // 收集操作系统信息
        collectOSInfo();
        
        // 收集CPU信息
        collectCPUInfo();
        
        // 收集系统RAM信息
        collectRAMInfo();
        
        // 收集设备信息
        collectDeviceInfo();
        
        // 收集屏幕信息
        collectScreenInfo();
    }

    OSXDeviceInfo::~OSXDeviceInfo()
    {

    }
    
    void OSXDeviceInfo::collectOSInfo()
    {
        @autoreleasepool
        {
            if (mSWVersion.empty())
            {
                NSBundle *bundle = [NSBundle mainBundle];
                if (bundle != nil)
                {
                    NSString *str = [[bundle infoDictionary]
                                     objectForKey:@"CFBundleVersion"];
                    if (str != nil)
                    {
                        const char *utf8 = [str UTF8String];
                        if (utf8 != nullptr)
                        {
                            mSWVersion = utf8;
                        }
                    }
                }
            }

            if (mOSVersion.empty())
            {
                NSString *ver = [[NSProcessInfo processInfo]
                                 operatingSystemVersionString];
                if (ver != nil)
                {
                    const char *utf8 = [ver UTF8String];
                    if (utf8 != nullptr)
                    {
                        mOSVersion = utf8;
                    }
                }
            }
        }
    }
    
    void OSXDeviceInfo::collectCPUInfo()
    {
        // CPU Type
        if (mCPUType.empty())
        {
            char buf[128] = {0};
            size_t buflen = sizeof(buf);
            if (sysctlbyname("machdep.cpu.brand_string", buf, &buflen, nullptr, 0) == 0 && buflen > 0)
            {
                buf[sizeof(buf) - 1] = '\0';
                mCPUType = buf;
            }
        }
        
        // CPU Architecture
        if (mCPUArchitecture.empty())
        {
            cpu_type_t type = 0;
            size_t size = sizeof(type);
            const bool hasType = (sysctlbyname("hw.cputype", &type, &size, nullptr, 0) == 0);
            cpu_subtype_t subtype = 0;
            size = sizeof(subtype);
            const bool hasSubtype = (sysctlbyname("hw.cpusubtype", &subtype, &size, nullptr, 0) == 0);
            std::stringstream ss;

            if (!hasType)
            {
                ss << "Unknown";
            }
            else if (CPU_TYPE_ARM64 == type)
            {
                ss << "ARM64";
                if (hasSubtype)
                {
                    switch (subtype)
                    {
                    case CPU_SUBTYPE_ARM64_ALL:
                        ss << " (all)";
                        break;
                    case CPU_SUBTYPE_ARM64_V8:
                        ss << "v8";
                        break;
#ifdef CPU_SUBTYPE_ARM64E
                    case CPU_SUBTYPE_ARM64E:
                        ss << "e";
                        break;
#endif
                    default:
                        ss << "(" << subtype << ")";
                        break;
                    }
                }
            }
            else if (CPU_TYPE_X86_64 == type)
            {
                ss << "x86_64";
                if (hasSubtype)
                {
                    switch (subtype)
                    {
                    case CPU_SUBTYPE_X86_64_ALL:
                        break;
#ifdef CPU_SUBTYPE_X86_64_H
                    case CPU_SUBTYPE_X86_64_H:
                        ss << "h";
                        break;
#endif
                    default:
                        ss << "(" << subtype << ")";
                        break;
                    }
                }
            }
            else if (CPU_TYPE_X86 == type)
            {
                ss << "x86";
                if (hasSubtype)
                {
                    switch (subtype)
                    {
                    case CPU_SUBTYPE_386:            ss << "(386)"; break;
                    case CPU_SUBTYPE_486:            ss << "(486)"; break;
                    case CPU_SUBTYPE_586:            ss << "(586)"; break;
                    case CPU_SUBTYPE_PENTPRO:        ss << "(Pentium Pro)"; break;
                    case CPU_SUBTYPE_PENTII_M3:      ss << "(Pentium M3)"; break;
                    case CPU_SUBTYPE_PENTII_M5:      ss << "(Pentium M5)"; break;
                    case CPU_SUBTYPE_CELERON:        ss << "(Celeron)"; break;
                    case CPU_SUBTYPE_CELERON_MOBILE: ss << "(Celeron Mobile)"; break;
                    case CPU_SUBTYPE_PENTIUM_3:      ss << "(Pentium 3)"; break;
                    case CPU_SUBTYPE_PENTIUM_3_M:    ss << "(Pentium 3 M)"; break;
                    case CPU_SUBTYPE_PENTIUM_3_XEON: ss << "(Pentium 3 XEON)"; break;
                    case CPU_SUBTYPE_PENTIUM_M:      ss << "(Pentium M)"; break;
                    case CPU_SUBTYPE_PENTIUM_4:      ss << "(Pentium 4)"; break;
                    case CPU_SUBTYPE_PENTIUM_4_M:    ss << "(Pentium 4 M)"; break;
                    case CPU_SUBTYPE_ITANIUM:        ss << "(Itanium)"; break;
                    case CPU_SUBTYPE_ITANIUM_2:      ss << "(Itanium 2)"; break;
                    case CPU_SUBTYPE_XEON:           ss << "(XEON)"; break;
                    case CPU_SUBTYPE_XEON_MP:        ss << "(XEON MP)"; break;
                    default:                         ss << "(" << subtype << ")"; break;
                    }
                }
            }
            else if (CPU_TYPE_ARM == type)
            {
                ss << "ARM";
                if (hasSubtype)
                {
                    switch (subtype)
                    {
                    case CPU_SUBTYPE_ARM_V6: ss << "v6"; break;
                    case CPU_SUBTYPE_ARM_V7: ss << "v7"; break;
                    case CPU_SUBTYPE_ARM_V8: ss << "v8"; break;
                    default:                 ss << "(" << subtype << ")"; break;
                    }
                }
            }
            else if (CPU_TYPE_POWERPC == type)
            {
                ss << "PowerPC";
            }
            else if (CPU_TYPE_POWERPC64 == type)
            {
                ss << "PowerPC 64";
            }
            else if (CPU_TYPE_SPARC == type)
            {
                ss << "Sparc";
            }
            else
            {
                ss << "Unknown : " << type;
            }
            
            mCPUArchitecture = ss.str();
        }
        
        // CPU Cores
        if (mCPUCores == 0)
        {
            int cores = 0;
            size_t size = sizeof(cores);
            if (sysctlbyname("hw.physicalcpu", &cores, &size, nullptr, 0) == 0 && cores > 0)
            {
                mCPUCores = cores;
            }
            else
            {
                size = sizeof(cores);
                if (sysctlbyname("hw.ncpu", &cores, &size, nullptr, 0) == 0 && cores > 0)
                {
                    mCPUCores = cores;
                }
                else
                {
                    long onln = sysconf(_SC_NPROCESSORS_ONLN);
                    if (onln > 0)
                    {
                        mCPUCores = static_cast<int32_t>(onln);
                    }
                }
            }
        }

        // 在受限沙盒环境下 machdep.cpu.brand_string 可能不可读，回退到已识别的架构名
        if (mCPUType.empty() && !mCPUArchitecture.empty())
        {
            mCPUType = mCPUArchitecture;
        }
    }
    
    void OSXDeviceInfo::collectRAMInfo()
    {
        if (mSystemRAM == 0)
        {
            int mib[2];
            mib[0] = CTL_HW;
            mib[1] = HW_MEMSIZE;
            uint64_t totalMemory = 0;
            size_t size = sizeof(totalMemory);
            if (sysctl(mib, 2, &totalMemory, &size, nullptr, 0) == 0)
            {
                mSystemRAM = totalMemory / (1024ULL * 1024ULL);
            }
        }
    }
    
    void OSXDeviceInfo::collectDeviceInfo()
    {
        @autoreleasepool
        {
            // Device Version
            if (mHWVersion.empty())
            {
                char buf[64] = {0};
                size_t buflen = sizeof(buf);
                
                int mib[2];
                mib[0] = CTL_HW;
                mib[1] = HW_MODEL;
                if (sysctl(mib, 2, buf, &buflen, nullptr, 0) == 0 && buflen > 0)
                {
                    buf[sizeof(buf) - 1] = '\0';
                    mHWVersion = String(buf);
                }
            }
            
            // Device ID
            if (mDeviceID.empty())
            {
                io_service_t platformExpert = 0;
#if defined(__MAC_OS_X_VERSION_MAX_ALLOWED) && __MAC_OS_X_VERSION_MAX_ALLOWED >= 120000
                mach_port_t mainPort = kIOMainPortDefault;
#else
                mach_port_t mainPort = kIOMasterPortDefault;
#endif
                platformExpert = IOServiceGetMatchingService(mainPort, IOServiceMatching("IOPlatformExpertDevice"));
                
                if (platformExpert != 0)
                {
                    CFTypeRef serialNumberAsCFString = IORegistryEntryCreateCFProperty(
                        platformExpert, CFSTR("IOPlatformUUID"), kCFAllocatorDefault, 0);
                    if (serialNumberAsCFString != nullptr)
                    {
                        if (CFGetTypeID(serialNumberAsCFString) == CFStringGetTypeID())
                        {
#if __has_feature(objc_arc)
                            NSString *uuidStr = (__bridge NSString *)serialNumberAsCFString;
#else
                            NSString *uuidStr = (NSString *)serialNumberAsCFString;
#endif
                            const char *utf8 = [uuidStr UTF8String];
                            if (utf8 != nullptr)
                            {
                                mDeviceID = utf8;
                            }
                        }
                        CFRelease(serialNumberAsCFString);
                    }
                    
                    IOObjectRelease(platformExpert);
                }
            }
        }
    }
    
    void OSXDeviceInfo::collectScreenInfo()
    {
        // 使用 CoreGraphics 查询主显示器信息，避免在 CLI/无头/沙盒环境下
        // 调用 AppKit [NSScreen mainScreen] 触发 HIServices _RegisterApplication abort。
        CGDirectDisplayID displayID = CGMainDisplayID();
        if (displayID == kCGNullDirectDisplay)
        {
            mScreenWidth = 0;
            mScreenHeight = 0;
            mScreenDPI = 72.0f;
            return;
        }

        CGDisplayModeRef mode = CGDisplayCopyDisplayMode(displayID);
        if (mode != nullptr)
        {
            const size_t pixelWidth = CGDisplayModeGetPixelWidth(mode);
            const size_t pixelHeight = CGDisplayModeGetPixelHeight(mode);
            const size_t logicalWidth = CGDisplayModeGetWidth(mode);
            CGDisplayModeRelease(mode);

            mScreenWidth = static_cast<int32_t>(pixelWidth);
            mScreenHeight = static_cast<int32_t>(pixelHeight);
            const float scale = (logicalWidth > 0 && pixelWidth > 0)
                ? (static_cast<float>(pixelWidth) / static_cast<float>(logicalWidth))
                : 1.0f;
            mScreenDPI = 72.0f * scale;
        }
        else
        {
            mScreenWidth = static_cast<int32_t>(CGDisplayPixelsWide(displayID));
            mScreenHeight = static_cast<int32_t>(CGDisplayPixelsHigh(displayID));
            mScreenDPI = 72.0f;
        }
    }

    uint32_t OSXDeviceInfo::getPlatform() const
    {
        return E_PLATFORM_OSX;
    }

    const String &OSXDeviceInfo::getSoftwareVersion() const
    {
        return mSWVersion;
    }

    void OSXDeviceInfo::setSoftwareVersion(const char *version)
    {
        mSWVersion = (version != nullptr) ? version : "";
    }

    const String &OSXDeviceInfo::getOSVersion() const
    {
        return mOSVersion;
    }

    const String &OSXDeviceInfo::getDeviceVersion() const
    {
        return mHWVersion;
    }
    
    const String &OSXDeviceInfo::getCPUArchitecture() const
    {
        return mCPUArchitecture;
    }

    int32_t OSXDeviceInfo::getScreenWidth() const
    {
        return mScreenWidth;
    }

    int32_t OSXDeviceInfo::getScreenHeight() const
    {
        return mScreenHeight;
    }

    float OSXDeviceInfo::getScreenDPI() const
    {
        return mScreenDPI;
    }

//    const String &OSXDeviceInfo::getMacAddress() const
//    {
//        if (mMacAddress.empty())
//        {
//            NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
//            kern_return_t kr;
//            CFMutableDictionaryRef matchDict;
//            io_iterator_t iterator;
//            io_registry_entry_t entry;
//
//            matchDict = IOServiceMatching("IOEthernetInterface");
//            kr = IOServiceGetMatchingServices(kIOMasterPortDefault, matchDict, &iterator);
//
//            NSDictionary *resultInfo = nil;
//
//            while ((entry = IOIteratorNext(iterator)) != 0)
//            {
//                CFMutableDictionaryRef properties=NULL;
//                kr = IORegistryEntryCreateCFProperties(entry,
//                                                       &properties,
//                                                       kCFAllocatorDefault,
//                                                       kNilOptions);
//                if (properties)
//                {
//                    resultInfo = (NSDictionary *)properties;
//                    NSString *bsdName = [resultInfo objectForKey:@"BSD Name"];
//                    NSData *macData = [resultInfo objectForKey:@"IOMACAddress"];
//                    if (!macData)
//                    {
//                        continue;
//                    }
//
//                    NSMutableString *macAddress = [[NSMutableString alloc] init];
//                    uint8_t *bytes = (uint8_t *)[macData bytes];
//                    for (int i = 0; i < macData.length - 1; i++)
//                    {
//                        [macAddress appendFormat:@"%02x", *(bytes+i)];
//                        [macAddress appendString:@"-"];
//                    }
//
//                    [macAddress appendFormat:@"%02x", *(bytes + macData.length - 1)];
//
//                    //打印Mac地址
//                    if (bsdName && macAddress)
//                    {
//                        mMacAddress = [macAddress UTF8String];
//                    }
//
//                    [macAddress release];
//                    CFRelease(properties);
//                    break;
//                }
//            }
//
//            IOObjectRelease(iterator);
//            [pool release];
//        }
//
//        return mMacAddress;
//    }

    const String &OSXDeviceInfo::getCPUType() const
    {
        return mCPUType;
    }

    int32_t OSXDeviceInfo::getCPUCores() const
    {
        return mCPUCores;
    }

    uint64_t OSXDeviceInfo::getSystemRAM() const
    {
        return mSystemRAM;
    }

    const String &OSXDeviceInfo::getDeviceID() const
    {
        return mDeviceID;
    }
}
