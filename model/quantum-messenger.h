/*
 * Copyright (c) 2024 The qns-3 authors
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#ifndef QUANTUM_MESSENGER_H
#define QUANTUM_MESSENGER_H

#include "ns3/address.h"
#include "ns3/callback.h"
#include "ns3/ptr.h"

namespace ns3
{

class Node;
class Packet;
class Socket;

/**
 * @ingroup quantum
 * Exchanges packets over UDP, on IPv4 or IPv6.
 *
 * The quantum protocols use a messenger for their classical messages. It
 * owns two sockets: one sends and receives the replies, and one receives what
 * is sent to the address that Listen() was given.
 */
class QuantumMessenger
{
  public:
    /// Called for each received packet, with the socket address of its sender.
    using Handler = Callback<void, Ptr<Packet>, const Address&>;

    QuantumMessenger();
    ~QuantumMessenger();

    // A messenger owns sockets whose callbacks point to it.
    QuantumMessenger(const QuantumMessenger&) = delete;
    QuantumMessenger& operator=(const QuantumMessenger&) = delete;

    /**
     * Attach the messenger to a node.
     *
     * @param node The node whose network stack carries the packets.
     * @param handler Called for each received packet.
     */
    void Open(Ptr<Node> node, Handler handler);

    /**
     * Check whether the messenger is attached to a node.
     *
     * @return True between Open() and Close().
     */
    bool IsOpen() const;

    /**
     * Receive the packets sent to a socket address of the node.
     *
     * @param local The socket address: an IP address of the node and a UDP port.
     */
    void Listen(const Address& local);

    /**
     * Send a packet. A reply to it is passed to the handler.
     *
     * @param packet The packet.
     * @param to Socket address of the receiver.
     */
    void SendTo(Ptr<Packet> packet, const Address& to);

    /**
     * Close the sockets and detach from the node.
     */
    void Close();

  private:
    /**
     * Read the packets waiting on a socket.
     *
     * @param socket The socket.
     */
    void HandleRead(Ptr<Socket> socket);

    Ptr<Node> m_node;         //!< The node the messenger is attached to
    Handler m_handler;        //!< Called for each received packet
    Ptr<Socket> m_sendSocket; //!< Sends packets and receives the replies
    Ptr<Socket> m_recvSocket; //!< Receives the packets sent to the listening address
};

} // namespace ns3

#endif /* QUANTUM_MESSENGER_H */
