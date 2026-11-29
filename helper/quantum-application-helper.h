/*
 * Copyright (c) 2024 The qns-3 authors
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#ifndef QUANTUM_APPLICATION_HELPER_H
#define QUANTUM_APPLICATION_HELPER_H

#include "ns3/application-helper.h"
#include "ns3/ptr.h"

#include <string>

namespace ns3
{

class QuantumNode;
class QuantumPhyEntity;

/**
 * @ingroup quantum
 * Base class of the helpers that install quantum applications.
 *
 * On top of ApplicationHelper, the class knows on which node an application
 * belongs and which node it works with, and wires the classical messages
 * between the two: when it installs an application, it sets the PeerOwner,
 * Local and Remote attributes from the owner names and service names that
 * the derived helper declared. The nodes must therefore have their IP
 * addresses before Install() is called, as for the application helpers of
 * ns-3.
 */
class QuantumApplicationHelper : public ApplicationHelper
{
  public:
    /**
     * Constructor.
     *
     * @param typeId TypeId of the application to install.
     * @param qphyent The quantum physical entity of the network.
     */
    QuantumApplicationHelper(TypeId typeId, Ptr<QuantumPhyEntity> qphyent);

    using ApplicationHelper::Install;

    /**
     * Install the application on a quantum node.
     *
     * @param node The quantum node.
     * @return The installed application.
     */
    ApplicationContainer Install(Ptr<QuantumNode> node);

    /**
     * Install the application on the node it belongs to: the one that the
     * helper was constructed for.
     *
     * @return The installed application.
     */
    ApplicationContainer Install();

  protected:
    /**
     * Declare on which node Install() without argument installs.
     *
     * @param owner Owner name of the node.
     */
    void SetHome(const std::string& owner);

    /**
     * Name the node that the application works with. Install() sets the
     * PeerOwner attribute accordingly.
     *
     * @param owner Owner name of the node.
     */
    void SetPeer(const std::string& owner);

    /**
     * Name the node that the application works with, and make the
     * application send its messages to a service of that node. Install()
     * sets the PeerOwner and Remote attributes accordingly.
     *
     * @param owner Owner name of the node.
     * @param service Name of the service; see QuantumNode::GetServicePort().
     */
    void SetPeer(const std::string& owner, const std::string& service);

    /**
     * Name the service of one protocol between two nodes, so that several
     * instances of the protocol on a node do not share a port.
     *
     * @param protocol Name of the protocol; see QuantumService.
     * @param srcOwner Owner name of the node that starts the protocol.
     * @param dstOwner Owner name of the other node.
     * @return The service name.
     */
    static std::string MakeServiceName(const std::string& protocol,
                                       const std::string& srcOwner,
                                       const std::string& dstOwner);

    /**
     * Make the application receive messages on a service of its node.
     * Install() sets the Local attribute accordingly.
     *
     * @param service Name of the service; see QuantumNode::GetServicePort().
     */
    void SetService(const std::string& service);

    Ptr<Application> DoInstall(Ptr<Node> node) override;

  private:
    Ptr<QuantumPhyEntity> m_qphyent; //!< The quantum physical entity
    std::string m_home;              //!< Owner name of the node Install() installs on
    std::string m_service;           //!< Service the application receives on, if any
    std::string m_peerOwner;         //!< Owner name of the peer, if any
    std::string m_peerService;       //!< Service of the peer that messages are sent to
};

} // namespace ns3

#endif /* QUANTUM_APPLICATION_HELPER_H */
