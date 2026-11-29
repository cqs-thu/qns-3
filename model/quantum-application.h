/*
 * Copyright (c) 2024 The qns-3 authors
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#ifndef QUANTUM_APPLICATION_H
#define QUANTUM_APPLICATION_H

#include "quantum-messenger.h"
#include "quantum-protocol-header.h"

#include "ns3/address.h"
#include "ns3/application.h"
#include "ns3/event-id.h"
#include "ns3/event-impl.h"
#include "ns3/make-event.h"
#include "ns3/ptr.h"
#include "ns3/simulator.h"
#include "ns3/traced-callback.h"

#include <string>
#include <utility>
#include <vector>

namespace ns3
{

class DistributeEprProtocol;
class QuantumPhyEntity;

/**
 * @ingroup quantum
 * Base class of the quantum applications.
 *
 * A quantum protocol alternates local quantum operations with classical
 * messages. This class provides the classical half: it exchanges messages
 * with a peer, each a packet with a QuantumProtocolHeader, and hands each
 * received message to HandleMessage(). Derived classes implement the protocol
 * in DoStartApplication() and HandleMessage(), schedule their steps with
 * Schedule() so that stopping the application cancels them, and call
 * NotifyFinished() when the protocol ends.
 *
 * As in SourceApplication and SinkApplication, the peer is the socket address
 * in the Remote attribute and the application receives on the socket address
 * in the Local attribute. QuantumApplicationHelper fills in both when it
 * installs the application.
 *
 * An application that needs entanglement asks the Bell pair service of its
 * node, see GetEprProtocol().
 */
class QuantumApplication : public Application
{
  public:
    /**
     * Get the type ID.
     * @return The object TypeId.
     */
    static TypeId GetTypeId();

    QuantumApplication();
    ~QuantumApplication() override;

    /**
     * TracedCallback signature for the end of a protocol.
     *
     * @param app The application whose protocol has finished.
     */
    typedef void (*FinishedTracedCallback)(Ptr<const QuantumApplication> app);

  protected:
    void DoDispose() override;

    /**
     * Start the protocol; called once the application can send and receive.
     */
    virtual void DoStartApplication();

    /**
     * Handle a message from a peer.
     *
     * @param message The message.
     * @param from Socket address of the sender.
     */
    virtual void HandleMessage(const QuantumProtocolHeader& message, const Address& from);

    /**
     * Send a message to the peer set by the Remote attribute.
     *
     * @param message The message.
     */
    void SendMessage(const QuantumProtocolHeader& message);

    /**
     * Send a message to a given socket address, typically to reply to the
     * sender of a message passed to HandleMessage().
     *
     * @param message The message.
     * @param to Socket address of the receiver.
     */
    void SendMessageTo(const QuantumProtocolHeader& message, const Address& to);

    /**
     * Schedule a step of the protocol. It takes the arguments of
     * Simulator::Schedule(); unlike an event scheduled there, the step is
     * cancelled when the application stops.
     *
     * @tparam Ts \deduced Argument types.
     * @param delay Time until the step.
     * @param [in] args The function to call and its arguments.
     */
    template <typename... Ts>
    void Schedule(const Time& delay, Ts&&... args);

    /**
     * Schedule a step of the protocol for the current time, after the events
     * already scheduled for it; see Schedule().
     *
     * @tparam Ts \deduced Argument types.
     * @param [in] args The function to call and its arguments.
     */
    template <typename... Ts>
    void ScheduleNow(Ts&&... args);

    /**
     * Schedule a step of the protocol for the moment at which an owner holds
     * certain qubits: now if it holds them already, else when the last of
     * them has arrived over a quantum channel. Use this instead of waiting a
     * fixed time for a qubit. See Schedule().
     *
     * @tparam Ts \deduced Argument types.
     * @param owner Owner name of the node that must hold the qubits.
     * @param qubits Names of the qubits.
     * @param [in] args The function to call and its arguments.
     */
    template <typename... Ts>
    void ScheduleWhenOwned(const std::string& owner,
                           const std::vector<std::string>& qubits,
                           Ts&&... args);

    /**
     * Report that the protocol of this application has finished.
     *
     * This fires the Finished trace source. Applications do not compute
     * results themselves: a simulation script connects to the trace source and
     * reads what it wants from QuantumPhyEntity at that moment.
     */
    void NotifyFinished();

    /**
     * Get the quantum physical entity.
     *
     * @return The quantum physical entity.
     */
    Ptr<QuantumPhyEntity> GetQuantumPhyEntity() const;

    /**
     * Get the Bell pair service of the node the application is installed on.
     *
     * @return The protocol that distributes Bell pairs from this node.
     */
    Ptr<DistributeEprProtocol> GetEprProtocol() const;

    /**
     * Get the owner name of the node the application is installed on.
     *
     * @return The owner name.
     */
    std::string GetOwner() const;

    /**
     * Get the owner name of the node the application works with.
     *
     * @return The PeerOwner attribute; empty if the application has no peer.
     */
    std::string GetPeerOwner() const;

  private:
    void StartApplication() override;
    void StopApplication() override;

    /**
     * Take the header off a received packet and pass it to HandleMessage().
     *
     * @param packet The packet.
     * @param from Socket address of the sender.
     */
    void Receive(Ptr<Packet> packet, const Address& from);

    /**
     * Remember an event so that it can be cancelled.
     *
     * @param event The event.
     */
    void Track(const EventId& event);

    /**
     * Register an event with QuantumPhyEntity::WhenOwned() and remember it,
     * so that it can be cancelled.
     *
     * @param owner Owner name.
     * @param qubits Names of the qubits.
     * @param event The event.
     */
    void WaitFor(const std::string& owner,
                 const std::vector<std::string>& qubits,
                 const Ptr<EventImpl>& event);

    /**
     * Cancel the steps that have not run yet.
     */
    void CancelEvents();

    Address m_local;                       //!< Socket address to receive on, if any
    Address m_remote;                      //!< Socket address of the peer, if any
    std::string m_peerOwner;               //!< Owner name of the peer node, if any
    uint32_t m_packetSize{0};              //!< Minimum size of a message, in bytes
    QuantumMessenger m_messenger;          //!< Carries the classical messages
    std::vector<EventId> m_events;         //!< Steps scheduled with Schedule()
    std::vector<Ptr<EventImpl>> m_waiting; //!< Steps scheduled with ScheduleWhenOwned()
    std::size_t m_pruneAt{64};             //!< Size of m_events at which expired events are dropped

    /// Trace fired when a message is sent.
    TracedCallback<Ptr<const Packet>> m_txTrace;
    /// Trace fired when a message is received.
    TracedCallback<Ptr<const Packet>> m_rxTrace;
    /// Trace fired when the protocol has finished.
    TracedCallback<Ptr<const QuantumApplication>> m_finishedTrace;
};

template <typename... Ts>
void
QuantumApplication::Schedule(const Time& delay, Ts&&... args)
{
    Track(Simulator::Schedule(delay, std::forward<Ts>(args)...));
}

template <typename... Ts>
void
QuantumApplication::ScheduleNow(Ts&&... args)
{
    Track(Simulator::ScheduleNow(std::forward<Ts>(args)...));
}

template <typename... Ts>
void
QuantumApplication::ScheduleWhenOwned(const std::string& owner,
                                      const std::vector<std::string>& qubits,
                                      Ts&&... args)
{
    WaitFor(owner, qubits, Ptr<EventImpl>(MakeEvent(std::forward<Ts>(args)...), false));
}

} // namespace ns3

#endif /* QUANTUM_APPLICATION_H */
