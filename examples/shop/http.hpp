// A small HTTP server and client over POSIX sockets: what the role :api of the shop and the payment
// gateway of the real world need, and no more. One request per connection, IPv4, no TLS.
//
// Nothing in this file knows about dependency injection.
#pragma once

#include <cerrno>
#include <cstdint>
#include <cstring>
#include <expected>
#include <functional>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <utility>

#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

namespace shop::http {

using Error = std::string;

// The statuses that the shop answers with.
inline constexpr int ok = 200;
inline constexpr int bad_request = 400;
inline constexpr int not_found = 404;
inline constexpr int conflict = 409;
inline constexpr int internal_error = 500;
inline constexpr int unavailable = 503;

constexpr std::string_view reason_of(int status) {
    switch (status) {
    case ok:
        return "OK";
    case bad_request:
        return "Bad Request";
    case not_found:
        return "Not Found";
    case conflict:
        return "Conflict";
    case internal_error:
        return "Internal Server Error";
    case unavailable:
        return "Service Unavailable";
    default:
        return "Status";
    }
}

struct Request {
    std::string method;
    std::string path;
    std::string body;
};

struct Response {
    int status = ok;
    std::string body = {};
};

namespace detail {

inline constexpr int no_descriptor = -1;
// patience is how long a peer may stay silent, in seconds.
inline constexpr time_t patience = 10;
inline constexpr int backlog = 16;
inline constexpr std::size_t chunk = 4096;
// the largest message that is read: nothing the shop exchanges comes near it
inline constexpr std::size_t largest_message = 1 << 20;
inline constexpr std::string_view end_of_head = "\r\n\r\n";
inline constexpr std::string_view end_of_line = "\r\n";
inline constexpr int decimal = 10;
// poll waits without a limit when it is given this instead of a number of milliseconds
inline constexpr int without_limit = -1;

inline Error failed(std::string_view what) { return std::string(what) + ": " + std::strerror(errno); }

// Socket owns a file descriptor.
class Socket {
  public:
    Socket() = default;
    explicit Socket(int descriptor) : descriptor_(descriptor) {}
    Socket(Socket&& other) noexcept : descriptor_(std::exchange(other.descriptor_, no_descriptor)) {}
    Socket& operator=(Socket&& other) noexcept {
        std::swap(descriptor_, other.descriptor_);
        return *this;
    }
    ~Socket() {
        if (descriptor_ != no_descriptor) {
            ::close(descriptor_);
        }
    }

    int get() const noexcept { return descriptor_; }
    bool open() const noexcept { return descriptor_ != no_descriptor; }

  private:
    int descriptor_ = no_descriptor;
};

// be_patient bounds the time that a read or a write on a connection may wait.
inline void be_patient(int connection) {
    const timeval limit{patience, 0};
    ::setsockopt(connection, SOL_SOCKET, SO_RCVTIMEO, &limit, sizeof(limit));
    ::setsockopt(connection, SOL_SOCKET, SO_SNDTIMEO, &limit, sizeof(limit));
}

// address_of reads "host:port". An empty host is every address of the machine; "localhost" is the
// loopback address; anything else is a dotted IPv4 address.
inline std::expected<sockaddr_in, Error> address_of(std::string_view text) {
    constexpr int largest_port = 65535;
    const std::size_t colon = text.rfind(':');
    if (colon == std::string_view::npos) {
        return std::unexpected("\"" + std::string(text) + "\" is not an address: host:port expected");
    }
    const std::string host(text.substr(0, colon));
    const std::string_view port_text = text.substr(colon + 1);
    int port = 0;
    for (const char c : port_text) {
        if (c < '0' || c > '9' || port > largest_port) {
            port = largest_port + 1;
            break;
        }
        port = port * decimal + (c - '0');
    }
    if (port_text.empty() || port > largest_port) {
        return std::unexpected("\"" + std::string(port_text) + "\" is not a port");
    }
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(static_cast<std::uint16_t>(port));
    if (host.empty()) {
        address.sin_addr.s_addr = htonl(INADDR_ANY);
    } else if (host == "localhost") {
        address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    } else if (::inet_pton(AF_INET, host.c_str(), &address.sin_addr) != 1) {
        return std::unexpected("\"" + host + "\" is not an IPv4 address");
    }
    return address;
}

inline std::string to_text(const sockaddr_in& address) {
    char host[INET_ADDRSTRLEN] = {};
    ::inet_ntop(AF_INET, &address.sin_addr, host, sizeof(host));
    return std::string(host) + ":" + std::to_string(ntohs(address.sin_port));
}

inline std::expected<void, Error> send_all(int connection, std::string_view text) {
    while (!text.empty()) {
        const ssize_t sent = ::send(connection, text.data(), text.size(), MSG_NOSIGNAL);
        if (sent < 0 && errno == EINTR) {
            continue;
        }
        if (sent <= 0) {
            return std::unexpected(failed("cannot send"));
        }
        text.remove_prefix(static_cast<std::size_t>(sent));
    }
    return {};
}

// content_length returns what the header of that name says, if the head has one.
inline std::optional<std::size_t> content_length(std::string_view head) {
    constexpr std::string_view name = "content-length:";
    std::string lowered(head);
    for (char& c : lowered) {
        c = (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
    }
    const std::size_t at = lowered.find(name);
    if (at == std::string::npos) {
        return std::nullopt;
    }
    std::size_t length = 0;
    for (std::size_t i = at + name.size(); i < lowered.size() && lowered[i] != '\r'; ++i) {
        if (lowered[i] >= '0' && lowered[i] <= '9') {
            length = length * decimal + static_cast<std::size_t>(lowered[i] - '0');
        }
    }
    return length;
}

// Message is an HTTP message as it was read: its first line and its body.
struct Message {
    std::string first_line;
    std::string body;
};

// Without a Content-Length a request has no body, and the body of an answer is what comes until
// the peer closes the connection.
enum class Ending { with_the_head, with_the_connection };

// read_message reads the head of a message up to the empty line, and then the body: as many bytes
// as Content-Length says, or what the ending says when the head has no such header.
inline std::expected<Message, Error> read_message(int connection, Ending without_length) {
    std::string received;
    std::size_t head_end = std::string::npos;
    std::optional<std::size_t> expected_body;
    char buffer[chunk];
    for (;;) {
        if (head_end == std::string::npos) {
            head_end = received.find(end_of_head);
            if (head_end != std::string::npos) {
                expected_body = content_length(std::string_view(received).substr(0, head_end));
                if (!expected_body.has_value() && without_length == Ending::with_the_head) {
                    expected_body = 0;
                }
            }
        }
        if (head_end != std::string::npos && expected_body.has_value() &&
            received.size() >= head_end + end_of_head.size() + *expected_body) {
            break;
        }
        if (received.size() > largest_message) {
            return std::unexpected("the message is too large");
        }
        const ssize_t got = ::recv(connection, buffer, sizeof(buffer), 0);
        if (got < 0 && errno == EINTR) {
            continue;
        }
        if (got < 0) {
            return std::unexpected(failed("cannot receive"));
        }
        if (got == 0) {
            // the peer closed: the message is complete if its head is and its length was not said
            if (head_end == std::string::npos || expected_body.has_value()) {
                return std::unexpected("the connection was closed in the middle of a message");
            }
            break;
        }
        received.append(buffer, static_cast<std::size_t>(got));
    }
    Message message;
    message.first_line = received.substr(0, received.find(end_of_line));
    const std::size_t body_start = head_end + end_of_head.size();
    message.body = received.substr(body_start, expected_body.value_or(std::string::npos));
    return message;
}

}  // namespace detail

// form_value returns the value of a field of a form (name=value&name=value), decoded, or the
// empty text.
inline std::string form_value(std::string_view form, std::string_view name) {
    constexpr int hexadecimal = 16;
    auto digit = [](char c) -> int {
        if (c >= '0' && c <= '9') {
            return c - '0';
        }
        if (c >= 'a' && c <= 'f') {
            return c - 'a' + detail::decimal;
        }
        if (c >= 'A' && c <= 'F') {
            return c - 'A' + detail::decimal;
        }
        return -1;
    };
    while (!form.empty()) {
        const std::size_t end = form.find('&');
        const std::string_view field = form.substr(0, end);
        form.remove_prefix(end == std::string_view::npos ? form.size() : end + 1);
        const std::size_t equals = field.find('=');
        if (equals == std::string_view::npos || field.substr(0, equals) != name) {
            continue;
        }
        std::string value;
        const std::string_view encoded = field.substr(equals + 1);
        for (std::size_t i = 0; i < encoded.size(); ++i) {
            if (encoded[i] == '+') {
                value += ' ';
            } else if (encoded[i] == '%' && i + 2 < encoded.size() && digit(encoded[i + 1]) >= 0 &&
                       digit(encoded[i + 2]) >= 0) {
                value += static_cast<char>(digit(encoded[i + 1]) * hexadecimal + digit(encoded[i + 2]));
                i += 2;
            } else {
                value += encoded[i];
            }
        }
        return value;
    }
    return {};
}

// Server answers HTTP requests at an address, one after another, in a thread of its own.
class Server {
  public:
    using Handler = std::function<Response(const Request&)>;

    // listen opens a socket at "host:port" and starts to answer. Port 0 is any free port: address
    // tells which one it became.
    static std::expected<std::unique_ptr<Server>, Error> listen(std::string_view address, Handler handler) {
        const auto wanted = detail::address_of(address);
        if (!wanted.has_value()) {
            return std::unexpected(wanted.error());
        }
        detail::Socket listener(::socket(AF_INET, SOCK_STREAM, 0));
        if (!listener.open()) {
            return std::unexpected(detail::failed("cannot open a socket"));
        }
        const int reuse = 1;
        ::setsockopt(listener.get(), SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));
        if (::bind(listener.get(), reinterpret_cast<const sockaddr*>(&*wanted), sizeof(*wanted)) != 0) {
            return std::unexpected(detail::failed("cannot listen on " + std::string(address)));
        }
        if (::listen(listener.get(), detail::backlog) != 0) {
            return std::unexpected(detail::failed("cannot listen on " + std::string(address)));
        }
        sockaddr_in bound{};
        socklen_t size = sizeof(bound);
        if (::getsockname(listener.get(), reinterpret_cast<sockaddr*>(&bound), &size) != 0) {
            return std::unexpected(detail::failed("cannot tell the address of the socket"));
        }
        int wake[2] = {detail::no_descriptor, detail::no_descriptor};
        if (::pipe(wake) != 0) {
            return std::unexpected(detail::failed("cannot open a pipe"));
        }
        return std::unique_ptr<Server>(new Server(std::move(listener), detail::Socket(wake[0]), detail::Socket(wake[1]),
                                                  detail::to_text(bound), std::move(handler)));
    }

    Server(const Server&) = delete;
    Server& operator=(const Server&) = delete;
    ~Server() { stop(); }

    // address is where the server listens, as "host:port".
    const std::string& address() const noexcept { return address_; }

    // stop stops accepting requests and waits for the one that is being answered. A second call
    // does nothing.
    void stop() {
        if (!thread_.joinable()) {
            return;
        }
        const char byte = 0;
        while (::write(wake_write_.get(), &byte, 1) < 0 && errno == EINTR) {
        }
        thread_.join();
    }

  private:
    Server(detail::Socket listener, detail::Socket wake_read, detail::Socket wake_write, std::string address,
           Handler handler)
        : listener_(std::move(listener)), wake_read_(std::move(wake_read)), wake_write_(std::move(wake_write)),
          address_(std::move(address)), handler_(std::move(handler)), thread_([this] { serve(); }) {}

    // serve accepts connections until the pipe says to stop.
    void serve() {
        for (;;) {
            pollfd waited[2] = {{listener_.get(), POLLIN, 0}, {wake_read_.get(), POLLIN, 0}};
            if (::poll(waited, std::size(waited), detail::without_limit) < 0) {
                if (errno == EINTR) {
                    continue;
                }
                return;
            }
            if (waited[1].revents != 0) {
                return;
            }
            if ((waited[0].revents & POLLIN) != 0) {
                const detail::Socket connection(::accept(listener_.get(), nullptr, nullptr));
                if (connection.open()) {
                    answer(connection.get());
                }
            }
        }
    }

    void answer(int connection) {
        detail::be_patient(connection);
        const auto message = detail::read_message(connection, detail::Ending::with_the_head);
        Response response{bad_request, "the request could not be read\n"};
        if (message.has_value()) {
            // "METHOD path HTTP/1.1"
            const std::string& line = message->first_line;
            const std::size_t first = line.find(' ');
            const std::size_t second = line.find(' ', first == std::string::npos ? first : first + 1);
            if (first != std::string::npos && second != std::string::npos) {
                const Request request{line.substr(0, first), line.substr(first + 1, second - first - 1), message->body};
                try {
                    response = handler_(request);
                } catch (const std::exception& error) {
                    response = Response{internal_error, std::string(error.what()) + "\n"};
                }
            }
        }
        const std::string text = "HTTP/1.1 " + std::to_string(response.status) + " " +
                                 std::string(reason_of(response.status)) +
                                 "\r\nContent-Type: text/plain; charset=utf-8\r\nContent-Length: " +
                                 std::to_string(response.body.size()) + "\r\nConnection: close\r\n\r\n" + response.body;
        // a peer that does not read its answer is its own loss
        static_cast<void>(detail::send_all(connection, text));
    }

    detail::Socket listener_;
    detail::Socket wake_read_;
    detail::Socket wake_write_;
    std::string address_;
    Handler handler_;
    std::thread thread_;
};

// call sends one request and returns the answer. The address is "http://host:port/path".
inline std::expected<Response, Error> call(std::string_view method, std::string_view url, std::string_view body) {
    constexpr std::string_view scheme = "http://";
    constexpr std::size_t status_digits = 3;
    if (!url.starts_with(scheme)) {
        return std::unexpected("\"" + std::string(url) + "\" is not an http address");
    }
    const std::string_view rest = url.substr(scheme.size());
    const std::size_t slash = rest.find('/');
    const std::string_view host = rest.substr(0, slash);
    const std::string_view path = slash == std::string_view::npos ? std::string_view("/") : rest.substr(slash);
    const auto address = detail::address_of(host);
    if (!address.has_value()) {
        return std::unexpected(address.error());
    }
    const detail::Socket connection(::socket(AF_INET, SOCK_STREAM, 0));
    if (!connection.open()) {
        return std::unexpected(detail::failed("cannot open a socket"));
    }
    detail::be_patient(connection.get());
    if (::connect(connection.get(), reinterpret_cast<const sockaddr*>(&*address), sizeof(*address)) != 0) {
        return std::unexpected(detail::failed("cannot connect to " + std::string(host)));
    }
    const std::string request = std::string(method) + " " + std::string(path) + " HTTP/1.1\r\nHost: " +
                                std::string(host) +
                                "\r\nContent-Type: application/x-www-form-urlencoded\r\nContent-Length: " +
                                std::to_string(body.size()) + "\r\nConnection: close\r\n\r\n" + std::string(body);
    if (auto sent = detail::send_all(connection.get(), request); !sent.has_value()) {
        return std::unexpected(sent.error());
    }
    const auto message = detail::read_message(connection.get(), detail::Ending::with_the_connection);
    if (!message.has_value()) {
        return std::unexpected(message.error());
    }
    // "HTTP/1.1 200 OK"
    const std::size_t space = message->first_line.find(' ');
    if (space == std::string::npos || message->first_line.size() < space + 1 + status_digits) {
        return std::unexpected("\"" + message->first_line + "\" is not the first line of an answer");
    }
    int status = 0;
    for (std::size_t i = space + 1; i < space + 1 + status_digits; ++i) {
        status = status * detail::decimal + (message->first_line[i] - '0');
    }
    return Response{status, message->body};
}

}  // namespace shop::http
