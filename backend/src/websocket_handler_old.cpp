#include "websocket_handler.h"
#include <nlohmann/json.hpp>
#include <iostream>
#include <sstream>
#include <iomanip>
#include <regex>
#include <wincrypt.h>

#pragma comment(lib, "crypt32.lib")

using json = nlohmann::json;

// 辅助函数：Base64编码
std::string base64_encode(const std::vector<uint8_t>& data) {
    DWORD base64_len = 0;
    CryptBinaryToStringA(data.data(), data.size(), CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF, nullptr, &base64_len);
    
    std::string base64(base64_len, '\0');
    CryptBinaryToStringA(data.data(), data.size(), CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF, &base64[0], &base64_len);
    
    // 移除null终止符，但保留Base64填充字符'='
    if (base64_len > 0 && base64[base64_len - 1] == '\0') {
        base64.resize(base64_len - 1);
    }
    
    return base64;
}

// 辅助函数：SHA-1哈希
std::vector<uint8_t> sha1(const std::string& data) {
    HCRYPTPROV hProv = 0;
    HCRYPTHASH hHash = 0;
    std::vector<uint8_t> hash(20);
    DWORD hashLen = 20;
    
    CryptAcquireContext(&hProv, NULL, NULL, PROV_RSA_FULL, CRYPT_VERIFYCONTEXT);
    CryptCreateHash(hProv, CALG_SHA1, 0, 0, &hHash);
    CryptHashData(hHash, (BYTE*)data.c_str(), data.length(), 0);
    CryptGetHashParam(hHash, HP_HASHVAL, hash.data(), &hashLen, 0);
    
    CryptDestroyHash(hHash);
    CryptReleaseContext(hProv, 0);
    
    return hash;
}

// WebSocketSession implementation
WebSocketSession::WebSocketSession(tcp::socket socket)
    : socket_(std::move(socket))
    , read_buffer_(8192)
    , connected_(true)
    , handshake_done_(false)
{
}

void WebSocketSession::start() {
    doRead();
}

void WebSocketSession::doRead() {
    auto self(shared_from_this());
    socket_.async_read_some(
        asio::buffer(read_buffer_),
        [this, self](std::error_code ec, std::size_t length) {
            if (!ec) {
                if (length == 0) {
                    // Empty read, likely EOF
                    std::cout << "Empty read, connection closing" << std::endl;
                    connected_ = false;
                    return;
                }
                
                if (!handshake_done_) {
                    // WebSocket握手处理
                    std::string request(read_buffer_.begin(), read_buffer_.begin() + length);
                    
                    std::cout << "=== Handshake Request ===\n" << request << "\n=======================" << std::endl;
                    
                    // 提取Sec-WebSocket-Key
                    std::regex key_regex("Sec-WebSocket-Key: ([^\r\n]+)");
                    std::smatch match;
                    std::string accept_key;
                    
                    if (std::regex_search(request, match, key_regex)) {
                        std::string key = match[1].str();
                        std::cout << "Client Key: " << key << std::endl;
                        
                        // WebSocket魔术字符串
                        std::string magic = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
                        std::string combined = key + magic;
                        
                        // 计算SHA-1并Base64编码
                        auto hash = sha1(combined);
                        accept_key = base64_encode(hash);
                        
                        std::cout << "Accept Key: " << accept_key << std::endl;
                    } else {
                        std::cout << "ERROR: Could not find Sec-WebSocket-Key!" << std::endl;
                    }
                    
                    std::string response = 
                        "HTTP/1.1 101 Switching Protocols\r\n"
                        "Upgrade: websocket\r\n"
                        "Connection: Upgrade\r\n"
                        "Sec-WebSocket-Accept: " + accept_key + "\r\n\r\n";
                    
                    std::cout << "=== Handshake Response ===\n" << response << "=========================" << std::endl;
                    
                    // 使用同步写入，立即发送握手响应
                    std::error_code write_ec;
                    asio::write(socket_, asio::buffer(response), write_ec);
                    
                    if (write_ec) {
                        std::cout << "Handshake write error: " << write_ec.message() << std::endl;
                        connected_ = false;
                        return;
                    }
                    
                    handshake_done_ = true;
                    std::cout << "Handshake response sent, waiting for client frames..." << std::endl;
                    
                    // 给浏览器一点时间处理握手响应，然后再开始读取
                    std::this_thread::sleep_for(std::chrono::milliseconds(50));
                    
                    // 握手完成后继续读取WebSocket帧
                    doRead();
                } else {
                    // 处理WebSocket数据帧
                    if (length >= 2) {
                        uint8_t opcode = read_buffer_[0] & 0x0F;
                        bool masked = (read_buffer_[1] & 0x80) != 0;
                        uint8_t payload_len = read_buffer_[1] & 0x7F;
                        
                        std::cout << "Received frame: opcode=" << (int)opcode 
                                  << ", masked=" << masked 
                                  << ", len=" << (int)payload_len << std::endl;
                        
                        // 处理不同类型的帧
                        if (opcode == 0x08) {
                            // Close frame - 发送close frame响应
                            std::cout << "Client sent close frame, sending close acknowledgment" << std::endl;
                            std::vector<uint8_t> close_frame = {0x88, 0x00}; // FIN + Close opcode
                            std::error_code close_ec;
                            asio::write(socket_, asio::buffer(close_frame), close_ec);
                            connected_ = false;
                            return;
                        } else if (opcode == 0x09) {
                            // Ping frame - 回复pong
                            std::cout << "Received ping, sending pong" << std::endl;
                            std::vector<uint8_t> pong_frame = {0x8A, 0x00}; // Pong frame
                            std::error_code pong_ec;
                            asio::write(socket_, asio::buffer(pong_frame), pong_ec);
                            if (pong_ec) {
                                std::cout << "Pong write error: " << pong_ec.message() << std::endl;
                                connected_ = false;
                                return;
                            }
                            // 继续读取
                            doRead();
                            return;
                        } else if (opcode == 0x0A) {
                            // Pong frame - 忽略
                            std::cout << "Received pong" << std::endl;
                            doRead();
                            return;
                        } else if (opcode == 0x01 || opcode == 0x02) {
                            // Text or Binary frame from client
                            std::cout << "Received data frame from client" << std::endl;
                            doRead();
                            return;
                        }
                    }
                    
                    // 继续读取其他情况
                    doRead();
                }
            } else {
                if (ec == asio::error::eof) {
                    std::cout << "Connection closed by peer (EOF)" << std::endl;
                } else {
                    std::cout << "Read error: " << ec.message() << std::endl;
                }
                connected_ = false;
            }
        });
}

void WebSocketSession::sendPointCloud(const std::string& json_data) {
    if (!connected_ || !handshake_done_) return;
    
    std::lock_guard<std::mutex> lock(write_mutex_);
    
    try {
        std::string frame = createWebSocketFrame(json_data);
        std::error_code ec;
        asio::write(socket_, asio::buffer(frame), ec);
        
        if (ec) {
            connected_ = false;
            std::cerr << "Send error: " << ec.message() << std::endl;
        }
    } catch (std::exception& e) {
        connected_ = false;
        std::cerr << "Send exception: " << e.what() << std::endl;
    }
}

std::string WebSocketSession::createWebSocketFrame(const std::string& data) {
    std::vector<uint8_t> frame;
    
    // FIN + Text frame
    frame.push_back(0x81);
    
    size_t len = data.size();
    if (len <= 125) {
        frame.push_back(static_cast<uint8_t>(len));
    } else if (len <= 65535) {
        frame.push_back(126);
        frame.push_back((len >> 8) & 0xFF);
        frame.push_back(len & 0xFF);
    } else {
        frame.push_back(127);
        for (int i = 7; i >= 0; i--) {
            frame.push_back((len >> (i * 8)) & 0xFF);
        }
    }
    
    // Payload
    frame.insert(frame.end(), data.begin(), data.end());
    
    return std::string(frame.begin(), frame.end());
}

bool WebSocketSession::parseWebSocketFrame(const std::vector<uint8_t>& data) {
    // 简化的WebSocket frame解析
    return true;
}

// WebSocketServer implementation
WebSocketServer::WebSocketServer(int port)
    : acceptor_(io_context_, tcp::endpoint(tcp::v4(), port))
    , running_(false)
{
    std::cout << "WebSocket server initialized on port " << port << std::endl;
}

WebSocketServer::~WebSocketServer() {
    stop();
}

void WebSocketServer::start() {
    if (running_) return;
    
    running_ = true;
    doAccept();
    
    io_thread_ = std::thread([this]() {
        io_context_.run();
    });
    
    std::cout << "WebSocket server started" << std::endl;
}

void WebSocketServer::stop() {
    if (!running_) return;
    
    running_ = false;
    io_context_.stop();
    
    if (io_thread_.joinable()) {
        io_thread_.join();
    }
    
    std::lock_guard<std::mutex> lock(sessions_mutex_);
    sessions_.clear();
    
    std::cout << "WebSocket server stopped" << std::endl;
}

void WebSocketServer::doAccept() {
    acceptor_.async_accept(
        [this](std::error_code ec, tcp::socket socket) {
            if (!ec) {
                std::cout << "New client connected from " 
                          << socket.remote_endpoint().address().to_string() 
                          << std::endl;
                
                auto session = std::make_shared<WebSocketSession>(std::move(socket));
                
                {
                    std::lock_guard<std::mutex> lock(sessions_mutex_);
                    sessions_.insert(session);
                }
                
                session->start();
            }
            
            if (running_) {
                doAccept();
            }
        });
}

void WebSocketServer::broadcastPointCloud(const PointCloudUnitree& cloud, float sample_rate) {
    cleanupDisconnected();
    
    std::string json_str = cloudToJson(cloud, sample_rate);
    
    std::lock_guard<std::mutex> lock(sessions_mutex_);
    for (auto& session : sessions_) {
        session->sendPointCloud(json_str);
    }
}

void WebSocketServer::cleanupDisconnected() {
    std::lock_guard<std::mutex> lock(sessions_mutex_);
    
    auto it = sessions_.begin();
    while (it != sessions_.end()) {
        if (!(*it)->isConnected()) {
            std::cout << "Client disconnected" << std::endl;
            it = sessions_.erase(it);
        } else {
            ++it;
        }
    }
}

std::string WebSocketServer::cloudToJson(const PointCloudUnitree& cloud, float sample_rate) {
    json j;
    j["type"] = "pointcloud";
    j["timestamp"] = cloud.stamp;
    j["frame_id"] = cloud.id;
    j["point_count"] = cloud.points.size();
    j["ring_num"] = cloud.ringNum;
    j["sample_rate"] = sample_rate;
    
    json points_array = json::array();
    for (const auto& point : cloud.points) {
        json p;
        p["x"] = point.x;
        p["y"] = point.y;
        p["z"] = point.z;
        p["intensity"] = point.intensity;
        p["ring"] = point.ring;
        points_array.push_back(p);
    }
    j["points"] = points_array;
    
    return j.dump();
}

int WebSocketServer::getClientCount() const {
    std::lock_guard<std::mutex> lock(const_cast<std::mutex&>(sessions_mutex_));
    return static_cast<int>(sessions_.size());
}
