/*
 * Copyright (c) 2024 The qns-3 authors
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#include "ns3/example-as-test.h"
#include "ns3/test.h"

#include <string>

using namespace ns3;

/**
 * @ingroup quantum-tests
 * Test that a mistake of a simulation script stops the simulation with a
 * message that says what is wrong.
 *
 * Each test case runs quantum-refusal-example, which makes one mistake, and
 * compares what it prints with the .reflog file of the same name in this
 * directory. ns-3 tests its own fatal errors in the same way. The suite is
 * only built together with the examples, and it must run in the ns-3
 * directory, with the environment variable NS_LOG unset.
 */
class QuantumRefusalTestSuite : public TestSuite
{
  public:
    QuantumRefusalTestSuite()
        : TestSuite("quantum-refusal", Type::EXAMPLE)
    {
        for (const std::string mistake :
             {"discard", "send", "noise", "busy", "impatient", "absent", "twice", "nopeer"})
        {
            AddTestCase(new ExampleAsTestCase("quantum-refusal-" + mistake,
                                              "quantum-refusal-example",
                                              NS_TEST_SOURCEDIR,
                                              "--mistake=" + mistake,
                                              false),
                        TestCase::Duration::QUICK);
        }
    }
};

/// The instance that registers the suite.
static QuantumRefusalTestSuite g_quantumRefusalTestSuite;
