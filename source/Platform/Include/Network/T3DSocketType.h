/*******************************************************************************
 * MIT License
 *
 * Copyright (c) 2024 Answer Wong
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 ******************************************************************************/

#ifndef __T3D_SOCKET_TYPE_H__
#define __T3D_SOCKET_TYPE_H__


#include "T3DPlatformPrerequisites.h"
#include "T3DMacro.h"
#include "Memory/T3DMemory.h"


#if defined (T3D_OS_WINDOWS)
    #include <WinSock.h>
        //    #include <WinSock2.h>

    namespace Tiny3D
    {
        /// 展开为 WSAGetLastError()
        #define T3DGetError()               WSAGetLastError()
        /// 展开为 closesocket(s)
        #define T3DCloseSocket(s)           closesocket(s)
        /// 展开为 ioctlsocket(s, c, a)
        #define T3DIOCtlSocket(s, c, a)     ioctlsocket(s, c, a)

        /// 展开为 WSAEWOULDBLOCK
        #define T3D_EAGAIN                  WSAEWOULDBLOCK
        /// 展开为 WSAEINPROGRESS
        #define T3D_EINPROGRESS             WSAEINPROGRESS
        /// 展开为 WSAENOBUFS
        #define T3D_ENOBUFS                 WSAENOBUFS
        /// 展开为 WSAEINTR
        #define T3D_EINTR                   WSAEINTR
        /// 展开为 WSAETIMEDOUT
        #define T3D_ETIMEDOUT               WSAETIMEDOUT
        /// 展开为 WSAHOST_NOT_FOUND
        #define T3D_EHOSTNOTFOUND           WSAHOST_NOT_FOUND
        // #define INVALID_SOCKET           INVALID_SOCKET
        // #define SOCKET_ERROR         SOCKET_ERROR
        
        /// 命名空间 Tiny3D 内的地址长度类型，定义为 int
        typedef int socklen_t; 
    }
    
#else
    #include <sys/time.h>
    #include <stddef.h>
    #include <unistd.h>
    #include <stdlib.h>
    #include <sys/wait.h>
    #include <sys/Socket.h>
    #include <netinet/in.h>
    #include <sys/ioctl.h>
    #include <netdb.h>
    #include <sys/errno.h>
    #include <arpa/inet.h>

    /// 全局命名空间中的套接字描述符类型，定义为 int
    typedef int             SOCKET;
    /// 全局命名空间中的 IPv4 地址类型，定义为 sockaddr_in
    typedef sockaddr_in     SOCKADDR_IN;
    /// 全局命名空间中的通用地址类型，定义为 sockaddr
    typedef sockaddr        SOCKADDR;

    /// 展开为 errno
    #define T3DGetError()           errno
        
    /// 展开为 ::close(s)
    #define T3DCloseSocket(s)       ::close(s)
    /// 展开为 ioctl(s, c, a)
    #define T3DIOCtlSocket(s, c, a) ioctl(s, c, a)

    /// 展开为 EAGAIN
    #define T3D_EAGAIN              EAGAIN
    /// 展开为 EINPROGRESS
    #define T3D_EINPROGRESS         EINPROGRESS
    /// 展开为 ENOBUFS
    #define T3D_ENOBUFS             ENOBUFS
    /// 展开为 EINTR
    #define T3D_EINTR               EINTR
    /// 展开为 ETIMEDOUT
    #define T3D_ETIMEDOUT           ETIMEDOUT
    /// 定义为整数 133，不是 errno 宏
    #define T3D_EHOSTNOTFOUND       133
    /// 定义为 (-1)
    #define INVALID_SOCKET      (-1)
    /// 定义为 (-1)
    #define SOCKET_ERROR            (-1)
#endif
 

#endif  /*__T3D_SOCKET_TYPE_H__*/
