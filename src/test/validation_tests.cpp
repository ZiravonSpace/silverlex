// Copyright (c) 2014-2019 The Bitcoin Core developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#include <chainparams.h>
#include <net.h>
#include <signet.h>
#include <validation.h>

#include <test/util/setup_common.h>

#include <set>

#include <boost/test/unit_test.hpp>

BOOST_FIXTURE_TEST_SUITE(validation_tests, TestingSetup)

// Ziravon: SLT emission schedule
//   Block 1:                               one-time premine (nPremineAmount)
//   Blocks 2 .. nFounderRewardEndHeight:   miner subsidy + founder reward (nFounderRewardPerBlock)
//   Miner subsidy starts at 3630 coins and halves every nSubsidyHalvingInterval blocks.
static const CAmount INITIAL_MINER_SUBSIDY = 3630 * COIN;
// Exact total ever issued on mainnet: premine + founder reward + all mining subsidies.
static const CAmount EXPECTED_MAINNET_TOTAL_SUPPLY = CAmount{2263170473983869927};

// The miner part of the subsidy (block subsidy without the founder reward).
static CAmount MinerSubsidy(int nHeight, const Consensus::Params& consensusParams)
{
    CAmount nSubsidy = GetBlockSubsidy(nHeight, consensusParams);
    if (nHeight > 1 && nHeight <= consensusParams.nFounderRewardEndHeight) {
        nSubsidy -= consensusParams.nFounderRewardPerBlock;
    }
    return nSubsidy;
}

static void TestBlockSubsidyHalvings(const Consensus::Params& consensusParams)
{
    int maxHalvings = 64;
    CAmount nInitialSubsidy = INITIAL_MINER_SUBSIDY;

    CAmount nPreviousSubsidy = nInitialSubsidy * 2; // for height == 0
    BOOST_CHECK_EQUAL(nPreviousSubsidy, nInitialSubsidy * 2);
    for (int nHalvings = 0; nHalvings < maxHalvings; nHalvings++) {
        int nHeight = nHalvings * consensusParams.nSubsidyHalvingInterval;
        CAmount nSubsidy = MinerSubsidy(nHeight, consensusParams);
        BOOST_CHECK(nSubsidy <= nInitialSubsidy);
        BOOST_CHECK_EQUAL(nSubsidy, nPreviousSubsidy / 2);
        nPreviousSubsidy = nSubsidy;
    }
    BOOST_CHECK_EQUAL(MinerSubsidy(maxHalvings * consensusParams.nSubsidyHalvingInterval, consensusParams), 0);
}

static void TestBlockSubsidyHalvings(int nSubsidyHalvingInterval)
{
    Consensus::Params consensusParams;
    consensusParams.nSubsidyHalvingInterval = nSubsidyHalvingInterval;
    // No premine/founder reward here: only the halving schedule is tested.
    consensusParams.nPremineAmount = 0;
    consensusParams.nFounderRewardPerBlock = 0;
    consensusParams.nFounderRewardEndHeight = 0;
    TestBlockSubsidyHalvings(consensusParams);
}

BOOST_AUTO_TEST_CASE(block_subsidy_test)
{
    const auto chainParams = CreateChainParams(*m_node.args, CBaseChainParams::MAIN);
    TestBlockSubsidyHalvings(chainParams->GetConsensus()); // As in main
    TestBlockSubsidyHalvings(150); // As in regtest
    TestBlockSubsidyHalvings(1000); // Just another interval
}

BOOST_AUTO_TEST_CASE(premine_and_founder_reward_test)
{
    const auto chainParams = CreateChainParams(*m_node.args, CBaseChainParams::MAIN);
    const Consensus::Params& params = chainParams->GetConsensus();
    const int nEnd = params.nFounderRewardEndHeight;
    const int nInterval = params.nSubsidyHalvingInterval;

    BOOST_CHECK_EQUAL(params.nPremineAmount, 1000000000LL * COIN);
    BOOST_CHECK(params.nFounderRewardPerBlock > 0);
    BOOST_CHECK(nEnd > 1);

    // Block 1 pays only the premine.
    BOOST_CHECK_EQUAL(GetBlockSubsidy(1, params), params.nPremineAmount);
    // Blocks 2 .. nEnd pay miner subsidy + founder reward.
    BOOST_CHECK_EQUAL(GetBlockSubsidy(2, params), INITIAL_MINER_SUBSIDY + params.nFounderRewardPerBlock);
    BOOST_CHECK_EQUAL(GetBlockSubsidy(nEnd, params), (INITIAL_MINER_SUBSIDY >> (nEnd / nInterval)) + params.nFounderRewardPerBlock);
    // After nEnd only the miner subsidy remains.
    BOOST_CHECK_EQUAL(GetBlockSubsidy(nEnd + 1, params), INITIAL_MINER_SUBSIDY >> ((nEnd + 1) / nInterval));
}

BOOST_AUTO_TEST_CASE(subsidy_limit_test)
{
    const auto chainParams = CreateChainParams(*m_node.args, CBaseChainParams::MAIN);
    const Consensus::Params& params = chainParams->GetConsensus();
    const int nInterval = params.nSubsidyHalvingInterval;

    // GetBlockSubsidy() is constant between these heights, so the total can be summed exactly per segment.
    std::set<int> boundaries = {1, 2, params.nFounderRewardEndHeight + 1};
    for (int nHalvings = 0; nHalvings <= 64; nHalvings++) {
        boundaries.insert(nHalvings * nInterval);
    }

    CAmount nSum = 0;
    int nPrev = -1;
    for (int nHeight : boundaries) {
        if (nPrev >= 1) { // skip the genesis block (height 0)
            CAmount nSubsidy = GetBlockSubsidy(nPrev, params);
            BOOST_CHECK_EQUAL(GetBlockSubsidy(nHeight - 1, params), nSubsidy);
            BOOST_CHECK(MoneyRange(nSubsidy));
            nSum += nSubsidy * (nHeight - nPrev);
            BOOST_CHECK(MoneyRange(nSum));
        }
        nPrev = nHeight;
    }
    BOOST_CHECK_EQUAL(GetBlockSubsidy(64 * nInterval, params), 0);
    BOOST_CHECK_EQUAL(nSum, EXPECTED_MAINNET_TOTAL_SUPPLY);
    BOOST_CHECK(nSum <= MAX_MONEY);
}

BOOST_AUTO_TEST_SUITE_END()
