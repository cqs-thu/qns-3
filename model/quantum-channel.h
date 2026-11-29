/*
 * Copyright (c) 2024 The qns-3 authors
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#ifndef QUANTUM_CHANNEL_H
#define QUANTUM_CHANNEL_H

#include "ns3/channel.h"
#include "ns3/nstime.h"
#include "ns3/ptr.h"

#include <string>
#include <utility>
#include <vector>

namespace ns3
{

class Packet;
class QuantumErrorModel;
class QuantumNetDevice;

/**
 * @ingroup quantum
 * A quantum channel between two nodes.
 *
 * The name has two meanings, and this class is both. In ns-3 a channel is the
 * medium that links net devices: this channel links two QuantumNetDevice
 * objects, and a qubit that one of them sends arrives at the other after the
 * Delay of the channel. In quantum information a channel is a completely
 * positive, trace-preserving map: on arrival the qubit has undergone the map
 * that the ErrorModel of the channel gives for the time of flight, for
 * example a depolarizing channel.
 *
 * A classical ns-3 channel is the special case in which the map only acts on
 * the computational basis: a bit-flip channel is what RateErrorModel is for
 * bits. A qubit cannot be copied, so a quantum channel has two ends and never
 * broadcasts.
 *
 * Qubits can travel both ways. QuantumChannelHelper creates the channel and
 * its two devices.
 */
class QuantumChannel : public Channel
{
  public:
    /**
     * Get the type ID.
     * @return The object TypeId.
     */
    static TypeId GetTypeId();

    QuantumChannel();
    ~QuantumChannel() override;

    /**
     * Attach a device to the channel. A channel takes two devices.
     *
     * @param device The device.
     */
    void Attach(Ptr<QuantumNetDevice> device);

    /**
     * Carry a qubit to the other end of the channel.
     *
     * @param qubit Name of the qubit.
     * @param packet The packet that travels with the qubit.
     * @param src The device that sends.
     */
    void TransmitStart(const std::string& qubit, Ptr<Packet> packet, Ptr<QuantumNetDevice> src);

    std::size_t GetNDevices() const override;
    Ptr<NetDevice> GetDevice(std::size_t i) const override;

    /**
     * Get one of the two devices of the channel.
     *
     * @param i Index of the device, 0 for the source and 1 for the destination.
     * @return The device.
     */
    Ptr<QuantumNetDevice> GetQuantumDevice(std::size_t i) const;

    /**
     * Get the device at the other end.
     *
     * @param device One device of the channel.
     * @return The other device, or null if only one is attached.
     */
    Ptr<QuantumNetDevice> GetPeer(const QuantumNetDevice* device) const;

    /**
     * Get the time a qubit takes to cross the channel.
     *
     * @return The delay.
     */
    Time GetDelay() const;

    /**
     * Get the noise of the channel.
     *
     * @return The error model, or null if the channel uses the default of
     *         QuantumPhyEntity.
     */
    Ptr<QuantumErrorModel> GetErrorModel() const;

    /**
     * Set the noise of the channel.
     *
     * @param model The error model.
     */
    void SetErrorModel(Ptr<QuantumErrorModel> model);

  protected:
    void DoDispose() override;

  private:
    Time m_delay;                                 //!< Time of flight of a qubit
    Ptr<QuantumErrorModel> m_errorModel;          //!< Noise of the channel, if set
    std::vector<Ptr<QuantumNetDevice>> m_devices; //!< The devices at the two ends
};

} // namespace ns3

#endif /* QUANTUM_CHANNEL_H */
