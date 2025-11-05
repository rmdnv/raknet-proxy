# RakNet Proxy

A fast RakNet proxy for Minecraft Bedrock, written in C++.

## Features

* Forwards RakNet (Bedrock) UDP traffic
* Simple and lightweight

## Build

```bash
git clone https://github.com/ramdnn/raknet-proxy
cd raknet-proxy
mkdir build && cd build
cmake ..
make
```

## Usage

```bash
./raknet-proxy <listen_address:port> <downstream_address:port>
```

**Example:**

```bash
./raknet-proxy 0.0.0.0:19132 example.com:19132
```