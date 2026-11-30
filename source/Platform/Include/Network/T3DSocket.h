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

#ifndef __T3D_SOCKER_H__
#define __T3D_SOCKER_H__


#include "T3DPlatformPrerequisites.h"
#include "T3DNoncopyable.h"
#include "T3DPlatformErrorDef.h"
#include "T3DSocketType.h"
#include "Memory/T3DMemory.h"

// Android NDK <sys/endian.h> defines htons/ntohs/htonl/ntohl as macros,
// which conflict with our static member function names. Undefine them here.
#ifdef htons
#undef htons
#endif
#ifdef ntohs
#undef ntohs
#endif
#ifdef htonl
#undef htonl
#endif
#ifdef ntohl
#undef ntohl
#endif

namespace Tiny3D
{
    /**
     * \brief accept 成功后的回调
     * \remarks accept 以监听套接字为第一参数、已 attach 且状态写成 kConnected 的对象为第二参数调用它
     */
    using OnAccepted = TFunction<void(Socket *sockListen, Socket *sockClient)>;

    /**
     * \brief 连接完成或连接失败时的回调
     * \remarks 第一参数是发生事件的套接字。accept 对客户端传入 T3D_OK。handleEvent 在连接失败时传入 T3D_ERR_SOCKET_ERROR，在可写且 getSocketError() 为 0 时传入 T3D_OK
     */
    using OnConnected = TFunction<void(Socket*, TResult)>;

    /**
     * \brief 已连接套接字可读时的回调
     * \remarks handleEvent 调用它。返回值不等于 T3D_OK 时，状态先改为 kDisconnected，再 close()，然后以该返回值调用断开回调
     */
    using OnRecv = TFunction<TResult(Socket*)>;

    /**
     * \brief 已连接套接字可写时的回调
     * \remarks handleEvent 在可写分支调用它。返回值不等于 T3D_OK 且当时状态仍是 kConnected 时，close 会先以 T3D_OK 调用断开回调，随后本函数再以该返回值调用一次
     */
    using OnSend = TFunction<TResult(Socket*)>;

    /**
     * \brief 可由 setOnExceptionCallback 保存的回调
     * \remarks callOnException 在回调为真时调用并返回其结果，否则返回 T3D_OK。Socket.cpp 中没有其它函数调用 callOnException
     */
    using OnException = TFunction<TResult(Socket*)>;

    /**
     * \brief 套接字关闭或收发回调失败时的断开回调
     * \remarks close 在关闭前状态为 kConnected 时以 T3D_OK 调用。handleEvent 与 reset 的调用时机见对应函数
     */
    using OnDisconnected = TFunction<void(Socket*, TResult)>;
    
    /**
     * \brief 不可拷贝的 TCP/UDP 套接字。pollEvents 只轮询静态列表里处于 kConnecting 或 kConnected 的对象
     */
    class T3D_PLATFORM_API Socket : public Allocator, public Noncopyable
    {
        public:
        /**
         * \brief create 选用的传输协议
         * \remarks create 只判断是否等于 kUDP。等于则创建 UDP 数据报套接字，kUnknown 与 kTCP 都创建 TCP 流套接字
         */
        enum class Protocol : uint32_t
        {
            /// 数值 0。create 不单独处理，按 TCP 创建
            kUnknown = 0,
            /// 创建 AF_INET、SOCK_DGRAM、IPPROTO_UDP 套接字
            kUDP,
            /// 创建 AF_INET、SOCK_STREAM、IPPROTO_TCP 套接字
            kTCP
        };

        /**
         * \brief 套接字状态。成员初值为 kDisconnected
         */
        enum class State : uint32_t
        {
            /// 数值 0。close 与 reset 会写成它。handleEvent 在连接失败或接收回调失败时也会写成它
            kDisconnected = 0,
            /// listen 成功后写入
            kListening,
            /// connect 未按套接字错误返回时写入，此时还不会写成 kConnected
            kConnecting,
            /// accept 把客户端写成它。handleEvent 在连接中且可写、getSocketError() 为 0 时也写成它
            kConnected
        };

        /**
         * \brief 对静态列表中处于 kConnecting 或 kConnected 的套接字做一次 select，并调用 handleEvent
         * \param [in] timeout : 写入 timeval::tv_usec，tv_sec 固定为 0
         * \return 没有套接字进入 select 时返回 T3D_OK。::select 返回负数时返回 T3D_ERR_TIMEOUT，且不再调用 handleEvent。返回 0 或正数时，对仍处于 kConnecting 或 kConnected 的对象调用 handleEvent，并返回最后一次的结果
         * \note 循环条件把 prepareFdSet 的返回值与 INVALID_SOCKET 比较后再赋给 handle，handle 只能是 0 或 1，随后 nfds 为 2。kListening 不在这次遍历里
         */
        static TResult pollEvents(uint32_t timeout);

        /**
         * \brief 把 mSocket 设为 INVALID_SOCKET，并调用 enqueue(this)
         * \remarks 不检查 enqueue 的返回值。此时描述符仍是 INVALID_SOCKET；列表里已有相同描述符时 enqueue 返回 T3D_ERR_SOCKET_DUPLICATED，本对象不会进入列表
         */
        Socket();

        /**
         * \brief 调用 close()，再调用 dequeue(this)
         * \remarks close 把有效描述符关掉后 mSocket 已是 INVALID_SOCKET，dequeue 按这个数值查找
         */
        ~Socket() override;

        /**
         * \brief 按协议创建 AF_INET 套接字。msCount 从 0 变为 1 时先 startup(1, 1)
         * \param [in] eProtocol : 协议。默认 kTCP。只有 kUDP 创建数据报套接字，其它取值创建 TCP 流套接字
         * \return 调用成功返回 T3D_OK。startup 失败时返回 T3D_ERR_SOCKET_STARTUP 或 T3D_ERR_SOCKET_VERSION。socket() 返回 INVALID_SOCKET 时返回 T3D_ERR_SOCKET_CREATED
         * \remarks msCount 在 startup 之前自增。startup 失败时直接返回，不把计数减回。已有有效描述符时先 close()；close 把计数减到 0 时会 cleanup
         */
        TResult create(Protocol eProtocol = Protocol::kTCP);

        /**
         * \brief 保存接受连接回调
         * \param [in] onAccepted : 赋给 mOnAccepted，此处不调用
         */
        void setOnAcceptedCallback(const OnAccepted &onAccepted) { mOnAccepted = onAccepted; }

        /**
         * \brief 保存连接结果回调
         * \param [in] onConnected : 赋给 mOnConnected，此处不调用
         */
        void setOnConnectedCallback(const OnConnected &onConnected) { mOnConnected = onConnected; }

        /**
         * \brief 保存可读回调
         * \param [in] onRecv : 赋给 mOnRecv，此处不调用
         */
        void setOnRecvCallback(const OnRecv &onRecv) { mOnRecv = onRecv; }

        /**
         * \brief 保存可写回调
         * \param [in] onSend : 赋给 mOnSend，此处不调用
         */
        void setOnSendCallback(const OnSend &onSend) { mOnSend = onSend; }

        /**
         * \brief 保存异常回调
         * \param [in] onException : 赋给 mOnException，此处不调用
         * \note Socket.cpp 中没有函数调用 callOnException
         */
        void setOnExceptionCallback(const OnException &onException) { mOnException = onException; }

        /**
         * \brief 保存断开回调
         * \param [in] onDisconnected : 赋给 mOnDisconnected，此处不调用
         */
        void setOnDisconnectedCallback(const OnDisconnected &onDisconnected) { mOnDisconnected = onDisconnected; }

        /**
         * \brief 关闭当前描述符。关闭前状态为 kConnected 时先 shutdown，关闭后以 T3D_OK 调用断开回调
         * \return 调用成功返回 T3D_OK。mSocket 为 INVALID_SOCKET 时返回 T3D_ERR_SOCKET_INVALID，不修改状态与计数
         * \remarks 有效描述符都会 T3DCloseSocket，然后写成 INVALID_SOCKET，状态改为 kDisconnected。msCount 减到 0 时调用 cleanup。shutdown 的第二个参数是字面量 2，且只在关闭前状态为 kConnected 时调用
         */
        TResult close();

        /**
         * \brief 把原始描述符写入 mSocket
         * \param [in] socket : 赋给 mSocket 的描述符，不检查是否为 INVALID_SOCKET
         * \return 返回 T3D_OK
         * \remarks 不修改状态，也不修改 msCount
         */
        TResult attach(SOCKET socket);

        /**
         * \brief 取出当前描述符，并把 mSocket 写成 INVALID_SOCKET
         * \return 调用前的 mSocket。调用前已是 INVALID_SOCKET 时返回 INVALID_SOCKET
         * \remarks 不关闭描述符，也不修改状态与 msCount
         */
        SOCKET detach();

        /**
         * \brief 按地址字符串和端口发起连接，成功走到 connect 调用后把状态写成 kConnecting
         * \param [in] strHostAddress : 点分 IPv4 或交给 gethostbyname 的字符串。空字符串返回 T3D_ERR_INVALID_PARAM
         * \param [in] unHostPort : 主机序端口，经 T3D_HTONS 写入 sockaddr
         * \return 调用成功返回 T3D_OK。描述符无效返回 T3D_ERR_SOCKET_INVALID。inet_addr 得到 INADDR_NONE 且 gethostbyname 返回空时返回 T3D_ERR_SOCKET_DNS。::connect 返回 SOCKET_ERROR 且 T3DGetError() 不是 T3D_EAGAIN 时返回 T3D_ERR_SOCKET_ERROR
         * \remarks 地址不是点分 IPv4 时拷贝 hostent 的 h_addr_list[0]，不检查该项是否为空。::connect 直接成功时状态同样写成 kConnecting，不会在这里写成 kConnected。端口转换用的是 T3D_HTONS，不是 Socket::htons
         */
        TResult connect(const String &strHostAddress, uint16_t unHostPort);

        /**
         * \brief 按数值地址和端口发起连接，成功走到 connect 调用后把状态写成 kConnecting
         * \param [in] ulHostIP : 直接写入 sin_addr.s_addr，不再做字节序转换。值为 0 时返回 T3D_ERR_INVALID_PARAM
         * \param [in] unHostPort : 主机序端口，经 T3D_HTONS 写入 sockaddr
         * \return 调用成功返回 T3D_OK。描述符无效返回 T3D_ERR_SOCKET_INVALID。::connect 返回 SOCKET_ERROR 且 T3DGetError() 不是 T3D_EAGAIN 时返回 T3D_ERR_SOCKET_ERROR
         * \remarks ::connect 直接成功时状态同样写成 kConnecting。端口转换用的是 T3D_HTONS，不是 Socket::htons
         */
        TResult connect(unsigned long ulHostIP, uint16_t unHostPort);
        
        /**
         * \brief 监听连接，成功后把状态写成 kListening
         * \param [in] nConnectionBacklog : 传给 ::listen 的 backlog。默认 5
         * \return 调用成功返回 T3D_OK。mSocket 为 INVALID_SOCKET 时返回 T3D_ERR_SOCKET_INVALID。::listen 返回 SOCKET_ERROR 时返回 T3D_ERR_SOCKET_ERROR
         */
        TResult listen(int32_t nConnectionBacklog = 5);

        /**
         * \brief 把套接字绑到端口和地址
         * \param [in] unSocketPort : 主机序端口，经 T3D_HTONS 写入 sockaddr
         * \param [in] strSocketAddress : 点分地址。默认空字符串。空字符串时地址为 T3D_HTONL(INADDR_ANY)，否则为 inet_addr 的结果
         * \return 调用成功返回 T3D_OK。mSocket 为 INVALID_SOCKET 时返回 T3D_ERR_SOCKET_INVALID。::bind 返回 SOCKET_ERROR 时返回 T3D_ERR_SOCKET_ERROR
         * \remarks 不检查 inet_addr 是否返回 INADDR_NONE，也不修改状态。字节序转换用的是 T3D_HTONS 与 T3D_HTONL
         */
        TResult bind(uint16_t unSocketPort, const String &strSocketAddress = "");

        /**
         * \brief 接受一个连接，把新描述符交给 sockClient 并回调
         * \param [in,out] sockClient : 接受 attach 的对象。成功时其描述符被替换，状态写成 kConnected
         * \return 调用成功返回 T3D_OK。::accept 返回 INVALID_SOCKET 或 0 时返回 T3D_ERR_SOCKET_INVALID
         * \remarks 成功时先把 msCount 加一，再 attach，不检查 attach 的返回值。然后调用本对象的接受回调，以及 sockClient 的连接回调（参数为 T3D_OK）。不检查本对象的 mSocket
         */
        TResult accept(Socket &sockClient);

        /**
         * \brief 调用 ::recv 接收数据，flags 为 0
         * \param [in] pBuffer : 接收缓冲区，原样转成 char* 传给 ::recv，不检查空指针
         * \param [in] nBufLen : 传给 ::recv 的长度，不检查正负
         * \return 返回 ::recv 的返回值
         */
        int32_t recv(uchar_t *pBuffer, int32_t nBufLen);

        /**
         * \brief 调用 ::send 发送数据，flags 为 0
         * \param [in] pBuffer : 发送缓冲区，原样转成 char* 传给 ::send，不检查空指针
         * \param [in] nBufLen : 传给 ::send 的长度，不检查正负
         * \return 返回 ::send 的返回值
         */
        int32_t send(uchar_t *pBuffer, int32_t nBufLen);

        /**
         * \brief 调用 ::recvfrom 接收数据报
         * \param [in] pBuffer : 接收缓冲区，原样转成 char*，不检查空指针
         * \param [in] nBufLen : 传给 ::recvfrom 的长度
         * \param [in] strHostAddress : 空字符串时直接返回 -1。非空时经 inet_addr 写入临时 sockaddr，该 sockaddr 再作为 ::recvfrom 的地址输出缓冲，函数不会把来源地址写回本参数
         * \param [in] unHostPort : 主机序端口，经 T3D_HTONS 写入同一临时 sockaddr，不会被更新为来源端口
         * \return 地址为空时返回 -1，否则返回 ::recvfrom 的返回值
         * \remarks 不检查 inet_addr 是否为 INADDR_NONE，也不检查 mSocket
         */
        int32_t recvFrom(uchar_t *pBuffer, int32_t nBufLen, const String &strHostAddress, uint16_t unHostPort);

        /**
         * \brief 调用 ::sendto 发送数据报
         * \param [in] pBuffer : 发送缓冲区，原样转成 char*，不检查空指针
         * \param [in] nBufLen : 传给 ::sendto 的长度
         * \param [in] strHostAddress : 目的地址。空字符串时直接返回 -1。非空时经 inet_addr 写入 sockaddr
         * \param [in] unHostPort : 主机序目的端口，经 T3D_HTONS 写入 sockaddr
         * \return 地址为空时返回 -1，否则返回 ::sendto 的返回值
         * \remarks 不检查 inet_addr 是否为 INADDR_NONE，也不检查 mSocket
         */
        int32_t sendTo(uchar_t *pBuffer, int32_t nBufLen, const String &strHostAddress, uint16_t unHostPort);

        /// 状态等于 kConnected 时返回 true
        bool isConnected() const { return mState == State::kConnected; }

        /// 状态等于 kConnecting 时返回 true
        bool isConnecting() const { return mState == State::kConnecting; }

        /**
         * \brief 用 T3DIOCtlSocket 把 FIONBIO 设为 1
         * \return 调用成功返回 T3D_OK。返回 SOCKET_ERROR 时返回 T3D_ERR_SOCKET_ERROR
         * \remarks 不检查 mSocket。handleEvent 在连接成功分支里也会调用它，并忽略返回值
         */
        TResult setNonBlocking();

        /**
         * \brief 非断开状态时先 close()，最后把状态写成 kDisconnected、描述符写成 INVALID_SOCKET
         * \remarks close 因描述符无效提前返回且当时状态为 kConnected 时，再以 T3D_OK 调用断开回调。状态已经是 kDisconnected 时不调用 close，只覆盖 mState 与 mSocket
         */
        void reset();

        /**
         * \brief 用 setsockopt 设置 SO_SNDBUF
         * \param [in] nSize : 传给 setsockopt 的缓冲区大小，不检查取值
         * \return 调用成功返回 T3D_OK。setsockopt 返回 SOCKET_ERROR 时返回 T3D_ERR_SOCKET_ERROR
         */
        TResult setSendBufferSize(int32_t nSize);

        /**
         * \brief 用 setsockopt 设置 SO_RCVBUF
         * \param [in] nSize : 传给 setsockopt 的缓冲区大小，不检查取值
         * \return 调用成功返回 T3D_OK。setsockopt 返回 SOCKET_ERROR 时返回 T3D_ERR_SOCKET_ERROR
         */
        TResult setRecvBufferSize(int32_t nSize);

        /**
         * \brief 设置 SO_REUSEADDR。Windows 上不调用 setsockopt
         * \param [in] bReuse : 非 Windows 上为 true 时选项值为 1，否则为 0。Windows 上不读取
         * \return 非 Windows 上 setsockopt 成功返回 T3D_OK，返回 SOCKET_ERROR 时返回 T3D_ERR_SOCKET_ERROR。Windows 上直接返回 T3D_OK
         */
        TResult setReuseAddress(bool bReuse);

        /**
         * \brief 用 getsockname 取本地地址和端口
         * \param [out] rSockName : 成功时写入 inet_ntoa 得到的地址字符串
         * \param [out] rSockPort : 成功时写入 T3D_NTOHS 转换后的端口
         * \return 调用成功返回 T3D_OK。getsockname 返回 SOCKET_ERROR 或 inet_ntoa 返回空时返回 T3D_ERR_SOCKET_ERROR，此时不写两个输出参数
         */
        TResult getLocalName(String &rSockName, uint16_t &rSockPort) const;

        /**
         * \brief 用 getpeername 取对端地址和端口
         * \param [out] rPeerName : 成功时写入 inet_ntoa 得到的地址字符串
         * \param [out] rPeerPort : 成功时写入 T3D_NTOHS 转换后的端口
         * \return 调用成功返回 T3D_OK。getpeername 返回 SOCKET_ERROR 或 inet_ntoa 返回空时返回 T3D_ERR_SOCKET_ERROR，此时不写两个输出参数
         */
        TResult getPeerName(String &rPeerName, uint16_t &rPeerPort) const;

        /**
         * \brief 返回 T3DGetError() 的当前值
         * \return Windows 上为 WSAGetLastError()，其它平台为 errno
         */
        uint32_t getErrorCode() const;

        /**
         * \brief 对 SO_ERROR 调用 getsockopt
         * \return getsockopt 返回 SOCKET_ERROR 时返回 iSockErr；该变量只在声明时未赋值。getsockopt 成功时返回 0，不返回读到的 SO_ERROR
         */
        uint32_t getSocketError() const;

        /// 返回 mSocket。构造后、close 或 detach 之后为 INVALID_SOCKET
        SOCKET getSocketFD() const  { return mSocket; }

        /**
         * \brief 用 gethostbyname 解析域名，返回第一个地址的点分字符串
         * \param [in] strDomain : 域名。空字符串时返回空字符串
         * \return hostent 非空且 h_addr_list[0] 非空时返回 inet_ntoa 的结果，否则返回空字符串
         */
        static String getHostByName(const String &strDomain);

        /**
         * \brief 用 gethostbyname 解析域名，返回 h_addr 中的 s_addr
         * \param [in] strDomain : 域名。空字符串时返回 INADDR_NONE
         * \return hostent 非空且 h_addr 非空时返回该 s_addr，否则返回 INADDR_NONE
         */
        static ulong_t DNS(const String &strDomain);

        /**
         * \brief 用 inet_addr 判断字符串是否不能当作 IPv4 地址
         * \param [in] strDomain : 待判断字符串。空字符串时返回 false
         * \return inet_addr 的结果等于 INADDR_NONE 时返回 true，否则返回 false
         */
        static bool isDomain(const String &strDomain);

        /**
         * \brief 主机序 16 位值转到网络序：大端时原样返回，否则交换两个字节
         * \param [in] val : 主机序数值
         * \return 大端主机返回 val，否则返回 swap16(val)
         * \note connect、bind、recvFrom、sendTo 使用 T3D_HTONS，不调用本函数
         */
        static uint16_t htons(uint16_t val) { return isBigEndian() ? val : swap16(val); }

        /**
         * \brief 主机序 32 位值转到网络序：大端时原样返回，否则按 swap32 交换四个字节
         * \param [in] val : 主机序数值
         * \return 大端主机返回 val，否则返回 swap32(val)
         * \note bind 在地址为空时使用 T3D_HTONL，不调用本函数
         */
        static uint32_t htonl(uint32_t val) { return isBigEndian() ? val : swap32(val); }

        /**
         * \brief 网络序 16 位值转到主机序：大端时原样返回，否则交换两个字节
         * \param [in] val : 网络序数值
         * \return 大端主机返回 val，否则返回 swap16(val)
         * \note getLocalName 与 getPeerName 使用 T3D_NTOHS，不调用本函数
         */
        static uint16_t ntohs(uint16_t val) { return isBigEndian() ? val : swap16(val); }

        /**
         * \brief 网络序 32 位值转到主机序：大端时原样返回，否则按 swap32 交换四个字节
         * \param [in] val : 网络序数值
         * \return 大端主机返回 val，否则返回 swap32(val)
         */
        static uint32_t ntohl(uint32_t val) { return isBigEndian() ? val : swap32(val); }

    protected:
        /**
         * \brief 按状态把 mSocket 加入可读、可写或异常描述符集
         * \param [in,out] readfds : kConnected 时 FD_SET 本描述符
         * \param [in,out] writefds : kConnecting 或 kConnected 时 FD_SET 本描述符
         * \param [in,out] errorfds : kConnecting 或 kConnected 时 FD_SET 本描述符
         * \return mSocket 为 INVALID_SOCKET，或状态不是 kConnecting / kConnected 时返回 (int32_t)INVALID_SOCKET，否则返回 (int32_t)mSocket
         */
        int32_t prepareFdSet(fd_set &readfds, fd_set &writefds, fd_set &errorfds);

        /**
         * \brief 以给定超时调用 ::select
         * \param [in] nfds : 传给 ::select 的第一个参数
         * \param [in,out] readfds : 传给 ::select，不检查空指针
         * \param [in,out] writefds : 传给 ::select，不检查空指针
         * \param [in,out] errorfds : 传给 ::select，不检查空指针
         * \param [in] timeout : 写入 timeval::tv_usec，tv_sec 固定为 0
         * \return 返回 ::select 的返回值
         */
        static int32_t select(int32_t nfds, fd_set *readfds, fd_set *writefds, fd_set *errorfds, uint32_t timeout);

        /**
         * \brief 按 select 之后的描述符集处理连接、可读和可写
         * \param [in] readfds : 已连接时用 FD_ISSET 检查本描述符
         * \param [in] writefds : 连接中或已连接时用 FD_ISSET 检查本描述符
         * \param [in] errorfds : 只在 kConnecting 时检查。已连接分支不读它
         * \return mSocket 为 INVALID_SOCKET 时返回 T3D_ERR_INVALID_POINTER。连接失败时返回 T3D_ERR_SOCKET_ERROR。已连接时返回最后一次收或发回调的结果；没有进入这些分支时返回 T3D_OK
         * \remarks 连接中且异常描述符置位、同时 T3DGetError() 不是 T3D_EINPROGRESS 时，状态改为 kDisconnected，以 T3D_ERR_SOCKET_ERROR 调用连接回调，不关闭描述符。否则在可写时调用 getSocketError()：非 0 按同样方式失败；为 0 时忽略 setNonBlocking 的返回值，状态改为 kConnected，并以 T3D_OK 调用连接回调。已连接时先处理可读再处理可写
         */
        TResult handleEvent(fd_set &readfds, fd_set &writefds, fd_set &errorfds);
        
        /**
         * \brief Windows 上调用 WSAStartup(MAKEWORD(nVersionH, nVersionL))；其它平台不做系统调用
         * \param [in] nVersionH : 传给 MAKEWORD 的第一个参数。HIBYTE(wsaData.wVersion) 不等于它时判定版本不符
         * \param [in] nVersionL : 传给 MAKEWORD 的第二个参数。LOBYTE(wsaData.wVersion) 不等于它时判定版本不符
         * \return 非 Windows 返回 T3D_OK。Windows 上 WSAStartup 返回非 0 时先 WSACleanup，再返回 T3D_ERR_SOCKET_STARTUP。LOBYTE(wsaData.wVersion) 不等于 nVersionL 或 HIBYTE(wsaData.wVersion) 不等于 nVersionH 时先 WSACleanup，再返回 T3D_ERR_SOCKET_VERSION。否则返回 T3D_OK
         * \remarks create 固定调用 startup(1, 1)
         */
        TResult startup(int32_t nVersionH, int32_t nVersionL);
        
        /**
         * \brief Windows 上调用 WSACleanup；其它平台不做系统调用
         * \return 两种平台都返回 T3D_OK。Windows 不检查 WSACleanup 的返回值
         */
        TResult cleanup();

        /**
         * \brief 按 mSocket 数值把对象放进 msSockets
         * \param [in] socket : 要登记的对象。不检查空指针，直接读取 socket->mSocket
         * \return 列表中已有相同 mSocket 数值时返回 T3D_ERR_SOCKET_DUPLICATED，否则追加后返回 T3D_OK
         * \remarks 比较的是描述符数值，不是指针。构造时描述符同为 INVALID_SOCKET 会因此被判成重复
         */
        static TResult enqueue(Socket *socket);

        /**
         * \brief 按 mSocket 数值从 msSockets 删除第一个匹配项
         * \param [in] socket : 提供比较用的 mSocket。不检查空指针
         * \return 找不到相同描述符数值时返回 T3D_ERR_SOCKET_NOT_FOUND，删除后返回 T3D_OK
         * \remarks 比较的是描述符数值，不是指针。析构里 close 成功后描述符已是 INVALID_SOCKET
         */
        static TResult dequeue(Socket *socket);

        /// 把 0x1234 的首字节与 0x12 比较，相等则当前主机是大端
        static bool isBigEndian() { uint16_t x = 0x1234; return (*(unsigned char*)&x == 0x12); }

        /**
         * \brief 交换 16 位值的高低字节
         * \param [in] val : 待交换的值
         * \return 高字节与低字节对调后的结果
         */
        static uint16_t swap16(uint16_t val)
        {
            return ((((uint16_t)(val) & 0xff00) >> 8) | (((uint16_t)(val) & 0x00ff) << 8));
        }

        /**
         * \brief 反转 32 位值的四个字节
         * \param [in] val : 待交换的值
         * \return 四个字节按相反顺序拼出的结果
         */
        static uint32_t swap32(uint32_t val)
        {
            return ((((uint32_t)(val) & 0xff000000) >> 24) | (((uint32_t)(val) & 0x00ff0000) >> 8)
                | (((uint32_t)(val) & 0x0000ff00) << 8) | (((uint32_t)(val) & 0x000000ff) << 24));
        }

        /**
         * \brief 回调为真时调用 mOnAccepted(this, sockClient)
         * \param [in] sockClient : 传给回调的第二个参数，不检查空指针
         */
        void callOnAccepted(Socket *sockClient) { if (mOnAccepted) mOnAccepted(this, sockClient); }

        /**
         * \brief 回调为真时调用 mOnConnected(this, result)
         * \param [in] result : 传给回调的结果码
         */
        void callOnConnected(TResult result) { if (mOnConnected) mOnConnected(this, result); }

        /**
         * \brief 可读回调为真时返回其结果，否则返回 T3D_OK
         * \return mOnRecv 为真时返回 mOnRecv(this)，否则返回 T3D_OK
         */
        TResult callOnRecv() { return mOnRecv ? mOnRecv(this) : T3D_OK; }

        /**
         * \brief 可写回调为真时返回其结果，否则返回 T3D_OK
         * \return mOnSend 为真时返回 mOnSend(this)，否则返回 T3D_OK
         */
        TResult callOnSend() { return mOnSend ? mOnSend(this) : T3D_OK; };

        /**
         * \brief 异常回调为真时返回其结果，否则返回 T3D_OK
         * \return mOnException 为真时返回 mOnException(this)，否则返回 T3D_OK
         * \note Socket.cpp 中没有其它函数调用本函数
         */
        TResult callOnException() { return mOnException ? mOnException(this) : T3D_OK; }
        
        /**
         * \brief 断开回调为真时调用 mOnDisconnected(this, result)
         * \param [in] result : 传给回调的结果码
         */
        void callOnDisconnected(TResult result) { if (mOnDisconnected) mOnDisconnected(this, result); }

    protected:
        OnAccepted mOnAccepted {nullptr};
        OnConnected mOnConnected {nullptr};
        OnSend mOnSend {nullptr};
        OnRecv mOnRecv {nullptr};
        OnDisconnected mOnDisconnected {nullptr};
        OnException mOnException {nullptr};
        
        SOCKET mSocket {INVALID_SOCKET};
        State mState {State::kDisconnected};
        
        static int32_t  msCount;

        /// msSockets 的元素类型
        using Sockets = TList<Socket*>;
        static Sockets msSockets;
    };
}
 

#endif  /*__T3D_SOCKER_H__*/
