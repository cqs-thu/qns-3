/*
 * Copyright (c) 2024 The qns-3 authors
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#ifndef QUANTUM_APPLICATION_H
#define QUANTUM_APPLICATION_H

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
class Packet;
class QuantumPhyEntity;
class Socket;

/**
 * @ingroup quantum
 * Base class of the quantum applications.
 *
 * A quantum protocol alternates local quantum operations with classical
 * messages. This class provides the classical half: it exchanges messages
 * with a peer, each a packet with a QuantumProtocolHeader, and hands each
 * received message to HandleMessage(). Derived classes implement the protocol
 * in DoStartApplication() and HandleMessage(), and call NotifyFinished() when
 * the protocol ends.
 *
 * A step of a protocol is one event: a function of the application that does
 * everything the node does at that moment. A step that follows after a fixed
 * time is scheduled with Schedule(). A step that needs a qubit from another
 * node is scheduled with ScheduleWhenOwned(), so that it runs when the qubit
 * is there and not after a time that is hoped to be long enough.
 *
 * A qubit of a node is in use by one protocol at a time, which holds it; see
 * QuantumPhyEntity::HoldQubits(). An application holds the qubits that it
 * creates, the qubits that another application sends to it with
 * DistributeEpr(), and the qubits that one of its waiting steps has taken. It
 * holds them from the moment they enter the memory of its node until it
 * finishes, sends them away or discards them, and it writes no code for
 * this. A step of another application of the node that is scheduled with
 * ScheduleWhenOwned() waits until the qubit is free. This is how a protocol
 * uses the result of another one: it waits for the qubit, not for the other
 * protocol. So a protocol must report its end with NotifyFinished(), or its
 * result stays in use. Stopping the application cancels the steps that have
 * not run. The qubits that it still holds then stay held: the work on them
 * will never be done.
 *
 * As in SourceApplication and SinkApplication, the peer is the socket address
 * in the Remote attribute and the application receives on the socket address
 * in the Local attribute. QuantumApplicationHelper fills in both when it
 * installs the application.
 *
 * An application that needs entanglement with its peer calls
 * DistributeEpr(), which asks the Bell pair service of its node.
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

    /**
     * Check whether the protocol of the application has finished.
     *
     * @return True once the Finished trace source has fired.
     */
    bool IsFinished() const;

  protected:
    void DoDispose() override;
    void DoInitialize() override;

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
     * Create a Bell pair on this node and send its second qubit to the peer
     * application: the application on the node PeerOwner that receives on the
     * address in the Remote attribute. This application holds the first
     * qubit. The peer application holds the second one from the moment it
     * arrives, whether or not it has started; see
     * DistributeEprProtocol::DistributeEprTo().
     *
     * @param epr Unique names of the two qubits; the first stays on this node.
     */
    void DistributeEpr(const std::pair<std::string, std::string>& epr);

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
     * Schedule a step of the protocol for the moment at which an owner has
     * certain qubits in its memory and no other protocol holds them there:
     * the current time if that is so already, else the time at which the last
     * of them arrives or is freed. Use this instead of waiting a fixed time
     * for a qubit. When the step runs, this application takes the qubits: it
     * holds them from then on, so of two applications that wait for the same
     * free qubit only the first gets it.
     *
     * The step does not run inside the call, nor inside the event that
     * stores the qubit: it runs in a later event of the same time, on the
     * node of the application, or later in the event that is running the
     * waiting steps. The condition is tested right before the step runs,
     * so a qubit that its owner creates and sends away in one event is never
     * counted as held. Steps of one application that become ready together
     * run in one event, in the order in which they were scheduled; between
     * applications, the order is that of their events. See Schedule().
     *
     * @tparam Ts \deduced Argument types.
     * @param owner Owner name of the node that must have the qubits. With
     *              QuantumPhyEntity::SIMULATOR_OWNER the step runs when the
     *              qubits exist, none of them is crossing a channel, and no
     *              other protocol holds any of them at any node.
     * @param qubits Names of the qubits.
     * @param [in] args The function to call and its arguments.
     */
    template <typename... Ts>
    void ScheduleWhenOwned(const std::string& owner,
                           const std::vector<std::string>& qubits,
                           Ts&&... args);

    /**
     * Mark qubits as in use by this protocol, where that does not happen by
     * itself (see the class description). An exact variant that acts for its
     * peer needs this: the peer node has no application that a qubit could be
     * sent to, so the variant holds the qubit itself, right after it has sent
     * it. Until the protocol finishes, no other protocol can act on the
     * qubits as an owner, and a step that another application scheduled with
     * ScheduleWhenOwned() waits. If the application stops before it has
     * finished, the qubits stay held.
     *
     * @param qubits Names of the qubits.
     */
    void Hold(const std::vector<std::string>& qubits);

    /**
     * Report that the protocol of this application has finished.
     *
     * This frees the qubits that the protocol holds and fires the Finished
     * trace source. Every protocol calls it when its part is over, on every
     * node, or the qubits that it leaves stay in use. Applications do not
     * compute results themselves: a simulation script connects to the trace
     * source and reads what it wants from QuantumPhyEntity at that moment. A
     * qubit that the script creates in such a sink is held by nobody.
     */
    void NotifyFinished();

    /**
     * Get the quantum physical entity.
     *
     * @return The quantum physical entity; null unless the application runs.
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
     * Create the socket. It sends the messages and receives the replies, and
     * if the Local attribute is set, what is sent to that address.
     */
    void OpenSocket();

    /**
     * Read the messages that wait on the socket and pass each one to
     * HandleMessage().
     *
     * @param socket The socket.
     */
    void HandleRead(Ptr<Socket> socket);

    /**
     * Remember an event so that it can be cancelled.
     *
     * @param event The event.
     */
    void Track(const EventId& event);

    /**
     * Add a step to the steps that wait for qubits.
     *
     * @param owner Owner name.
     * @param qubits Names of the qubits.
     * @param step The step.
     */
    void WaitFor(const std::string& owner,
                 const std::vector<std::string>& qubits,
                 const Ptr<EventImpl>& step);

    /**
     * Note that a qubit has entered a memory or was freed by a protocol; sink
     * of the Store and Free trace sources of QuantumPhyEntity.
     *
     * @param owner Owner at whose node this happened.
     * @param qubit Name of the qubit.
     */
    void NotifyQubit(const std::string& owner, const std::string& qubit);

    /**
     * Run a step as the protocol that acts on the qubits.
     *
     * @param step The step.
     */
    void RunStep(Ptr<EventImpl> step);

    /**
     * Schedule RunWaiting() for the current time on the node of the
     * application, unless it is scheduled already.
     */
    void ScheduleRunWaiting();

    /**
     * Run the waiting steps that can run now.
     */
    void RunWaiting();

    /**
     * Cancel the steps that have not run, close the socket and stop
     * listening to the physical layer.
     */
    void Close();

    /// A step that waits for an owner to have qubits that no other protocol holds.
    struct Waiting
    {
        std::string owner;               //!< The owner
        std::vector<std::string> qubits; //!< The qubits
        Ptr<EventImpl> step;             //!< The step to run then
    };

    Address m_local;                   //!< Socket address to receive on, if any
    Address m_remote;                  //!< Socket address of the peer, if any
    std::string m_peerOwner;           //!< Owner name of the peer node, if any
    uint32_t m_packetSize{0};          //!< Minimum size of a message, in bytes
    Ptr<Socket> m_socket;              //!< Sends and receives the classical messages
    Ptr<QuantumPhyEntity> m_qphyent;   //!< The physical layer, while the application runs
    std::vector<EventId> m_events;     //!< Steps scheduled with Schedule()
    std::vector<Waiting> m_waiting;    //!< Steps scheduled with ScheduleWhenOwned(), in order
    bool m_runWaitingScheduled{false}; //!< RunWaiting() is scheduled and has not run
    bool m_finished{false};            //!< The protocol has finished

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
    Track(Simulator::Schedule(delay,
                              &QuantumApplication::RunStep,
                              this,
                              Ptr<EventImpl>(MakeEvent(std::forward<Ts>(args)...), false)));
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
