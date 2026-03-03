#include <iostream>
#include <vector>
#include <thread>
#include <mutex>
#include <netinet/in.h>
#include <unistd.h>
#include <cstring>
#include "allHeaders.h"

// Proxy servers list
std::vector<std::pair<std::string, int>> proxyServers = {
    {"127.0.0.1", 8001},
    {"127.0.0.1", 8002},
    {"127.0.0.1", 8003}
};

std::mutex mtx;
int currentProxy = 0; // Index

// Function to get the next proxy server using round-robin
std::pair<std::string, int> getNextProxy() {
    std::lock_guard<std::mutex> lock(mtx);
    std::pair<std::string, int> proxy = proxyServers[currentProxy];
    currentProxy = (currentProxy + 1) % proxyServers.size();
    return proxy;
}

// Function to handle the client request and forward it to the selected proxy
void handleClient(int clientSocket) {
    auto [proxyIP, proxyPort] = getNextProxy();

    // Connect to the selected proxy server
    int proxySocket = socket(AF_INET, SOCK_STREAM, 0);
    if (proxySocket < 0) {
        std::cerr << "Error creating proxy socket\n";
        close(clientSocket);
        return;
    }

    sockaddr_in proxyAddr{};
    proxyAddr.sin_family = AF_INET;
    proxyAddr.sin_port = htons(proxyPort);
    inet_pton(AF_INET, proxyIP.c_str(), &proxyAddr.sin_addr);

    if (connect(proxySocket, (struct sockaddr*)&proxyAddr, sizeof(proxyAddr)) < 0) {
        std::cerr << "Error connecting to proxy server: " << proxyIP << ":" << proxyPort << "\n";
        close(clientSocket);
        close(proxySocket);
        return;
    }

    // Forward data between client and proxy
    char buffer[4096];
    ssize_t bytesRead;
    bytesRead = recv(proxySocket, buffer, sizeof(buffer), 0);
    send(clientSocket, buffer, bytesRead, 0);
    while ((bytesRead = recv(clientSocket, buffer, sizeof(buffer), 0)) > 0) {
        send(proxySocket, buffer, bytesRead, 0);
        bytesRead = recv(proxySocket, buffer, sizeof(buffer), 0);
        send(clientSocket, buffer, bytesRead, 0);
    }

    close(clientSocket);
    close(proxySocket);
}

int main() {
    int loadBalancerSocket = socket(AF_INET, SOCK_STREAM, 0);
    if (loadBalancerSocket < 0) {
        std::cerr << "Error creating load balancer socket\n";
        return 1;
    }

    sockaddr_in lbAddr{};
    lbAddr.sin_family = AF_INET;
    lbAddr.sin_port = htons(9090); // Load balancer port
    lbAddr.sin_addr.s_addr = INADDR_ANY;

    if (bind(loadBalancerSocket, (struct sockaddr*)&lbAddr, sizeof(lbAddr)) < 0) {
        std::cerr << "Error binding load balancer socket\n";
        return 1;
    }

    if (listen(loadBalancerSocket, 10) < 0) {
        std::cerr << "Error listening on load balancer socket\n";
        return 1;
    }

    std::cout << "Load balancer listening on port 9090\n";

    while (true) {
        sockaddr_in clientAddr{};
        socklen_t clientLen = sizeof(clientAddr);
        int clientSocket = accept(loadBalancerSocket, (struct sockaddr*)&clientAddr, &clientLen);
        if (clientSocket < 0) {
            std::cerr << "Error accepting client connection\n";
            continue;
        }

        // Handle client in a separate thread
        std::thread clientThread(handleClient, clientSocket);
        clientThread.detach();
    }

    close(loadBalancerSocket);
    return 0;
}
