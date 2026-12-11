/* Copyright (c) 2024, Mikhail Kovalev
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are met:
 *
 * 1. Redistributions of source code must retain the above copyright notice, this
 *    list of conditions and the following disclaimer.
 *
 * 2. Redistributions in binary form must reproduce the above copyright notice,
 *    this list of conditions and the following disclaimer in the documentation
 *    and/or other materials provided with the distribution.
 *
 * 3. Neither the name of the copyright holder nor the names of its
 *    contributors may be used to endorse or promote products derived from
 *    this software without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
 * AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
 * DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
 * SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
 * CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
 * OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
 * OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

#include "kern_logger.hh"

#include <flanterm.h>
#include <messaging/messaging.hh>
#include <stdarg.h>
#include <types.hh>
#include "npf_config.h"

void printc(int c);
extern "C" void dbg_uart_putc(int c) { printc(c); }

void t_write_bochs(const char *str, u64 length);
extern flanterm_context *ft_ctx;


namespace kernel::log
{

Buffered_Logger global_logger;
Bochs_Logger bochs_logger;

void Logger::vprintf_nolock(const char *str, va_list arg)
{
    auto callback = [](int c, void *p) {
        auto *t = static_cast<Logger *>(p);
        char cc = (char)c;
        t->log_nolock(&cc, 1);
    };

    npf_vpprintf(callback, this, str, arg);
}

void Logger::printf(const char *str, ...)
{
    Auto_Lock_Scope scope_lock(logger_lock);

    va_list arg;
    va_start(arg, str);

    vprintf_nolock(str, arg);

    va_end(arg);
}

void Logger::printf_nolock(const char *str, ...)
{
    va_list arg;
    va_start(arg, str);

    vprintf_nolock(str, arg);

    va_end(arg);
}

void Logger::vprintf(const char *str, va_list arg)
{
    Auto_Lock_Scope scope_lock(logger_lock);

    vprintf_nolock(str, arg);
}

extern "C" int printf(const char *str, ...)
{
    va_list arg;
    va_start(arg, str);

    global_logger.vprintf(str, arg);

    va_end(arg);

    // TODO
    return 0;
}

void Logger::log(const char *str, size_t size)
{
    Auto_Lock_Scope local_lock(logger_lock);

    log_nolock(str, size);
}

void *memchr(const void *s, int c, size_t n)
{
    const unsigned char *p = (const unsigned char *)s;
    for (size_t i = 0; i < n; ++i) {
        if (p[i] == (unsigned char)c) {
            return (void *)(p + i);
        }
    }
    return nullptr;
}

void Logger::log_handle_endl(const char *str, size_t size)
{
    Auto_Lock_Scope local_lock(logger_lock);

    const char *current = str;
    while (current < str + size) {
        const char *next = (const char *)memchr(current, '\n', str + size - current);
        if (!next) {
            log_nolock(current, str + size - current);
            break;
        }
        log_nolock(current, next - current);
        log_nolock("\r\n", 2);
        current = next + 1;
    }
}

void Logger::log(const klib::string &str)
{
    Auto_Lock_Scope local_lock(logger_lock);

    log_nolock(str.c_str(), str.size());
}

void Bochs_Logger::log_nolock(const char *c, size_t size) { t_write_bochs(c, size); }

void Buffered_Logger::log_nolock(const char *c, size_t size)
{
    constexpr size_t buff_size = 508;

    auto *ptr  = ipc::Port::atomic_get_port(messaging_port_id);
    bool alive = false;
    if (ptr) {
        Auto_Lock_Scope port_lock(ptr->lock);
        alive = ptr->alive;
        // Check this since port might linger after getting deleted
    }
    if (alive) {
        struct Msg {
            u32 type = 0x40;
            char buff[buff_size];
        } var;

        size_t length   = size;
        const char *str = c;

        for (size_t i = 0; i < length; i += buff_size) {
            size_t l = min(length - i, buff_size);
            memcpy(var.buff, str, l);
            ptr->atomic_send_from_system((char *)&var, l + 4);
        }
    } else {
        log_buffer.append(c, size);
    }
}

void Buffered_Logger::set_port(ipc::Port *port, uint32_t /* flags */)
{
    Auto_Lock_Scope scope_lock(logger_lock);

    messaging_port_id = port->portno;

    Auto_Lock_Scope port_lock(port->lock);

    // TODO

    constexpr size_t buff_size = 508;

    struct Msg {
        u32 type = 0x40;
        char buff[buff_size];
    } var;

    size_t length   = log_buffer.length();
    const char *str = log_buffer.c_str();

    for (size_t i = 0; i < length; i += buff_size) {
        size_t buf_length = min(length - i, buff_size);
        memcpy(var.buff, str, buf_length);
        port->send_from_system((char *)&var, buf_length + 4);
    }

    log_buffer.clear();
}

void Serial_Logger::log_nolock(const char *c, size_t size)
{
    // if (ft_ctx)
    //     flanterm_write(ft_ctx, c, size);
    if (ft_ctx)
        for (size_t i = 0; i < size; ++i) {
            if (c[i] == '\n')
                flanterm_write(ft_ctx, "\r", 1);
            flanterm_write(ft_ctx, c + i, 1);
        }
    for (size_t i = 0; i < size; ++i) {
        const char cc = c[i];
        if (cc == '\n')
            dbg_uart_putc('\r');
        dbg_uart_putc(cc);
    }
}

} // namespace kernel::log