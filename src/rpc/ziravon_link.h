// Copyright (c) 2026 Ziravon Network
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#ifndef BITCOIN_RPC_ZIRAVON_LINK_H
#define BITCOIN_RPC_ZIRAVON_LINK_H

#if defined(HAVE_CONFIG_H)
#include <config/bitcoin-config.h>
#endif

#include <chain.h>
#include <chainparams.h>
#include <net.h>
#include <node/context.h>
#include <rpc/protocol.h>
#include <rpc/request.h>
#include <sync.h>
#include <univalue.h>
#include <util/system.h>
#include <validation.h>

/**
 * Ziravon Direct Solo Mining Link
 * Paired with ZIRAVON-GUI-Miner, ZIRAVON-GUI-Miner-i7, and ZIRAVON-solo-stratum
 * (src/gui/miner/ziravon_link.go).
 *
 * Leaves all consensus, validation, premine/founder, wallet, and MWEB code untouched:
 *  1. Optional `-allowsolowithoutpeers` (`allowsolowithoutpeers=1` in .conf, default 0):
 *     Allows bootstrapping Block #1 on the initial seed server or testing on a single PC
 *     without requiring a second connected peer.
 *  2. Paired Ziravon Direct Link handshake (`"ziravon_direct_link": "v1"`):
 *     When connected to >= 1 peer (`GetNodeCount > 0`) and caught up to `pindexBestHeader`,
 *     permits block template creation even if > 24h (`nMaxTipAge`) elapsed since the last block.
 */
static constexpr const char* ZIRAVON_DIRECT_LINK_FIELD = "ziravon_direct_link";
static constexpr const char* ZIRAVON_DIRECT_LINK_VERSION = "v1";

inline bool HasZiravonDirectLinkHandshake(const JSONRPCRequest& request)
{
    if (request.params.size() == 0 || !request.params[0].isObject()) {
        return false;
    }
    const UniValue& linkVal = find_value(request.params[0].get_obj(), ZIRAVON_DIRECT_LINK_FIELD);
    return linkVal.isStr() && linkVal.get_str() == ZIRAVON_DIRECT_LINK_VERSION;
}

inline void ZiravonEnforceSoloMiningReadiness(const JSONRPCRequest& request, const NodeContext& node) EXCLUSIVE_LOCKS_REQUIRED(cs_main)
{
    if (Params().IsTestChain()) {
        return;
    }

    if (gArgs.GetBoolArg("-allowsolowithoutpeers", false)) {
        return;
    }

    if (node.connman->GetNodeCount(CConnman::CONNECTIONS_ALL) == 0) {
        throw JSONRPCError(RPC_CLIENT_NOT_CONNECTED, PACKAGE_NAME " is not connected!");
    }

    if (::ChainstateActive().IsInitialBlockDownload()) {
        const CBlockIndex* tip = ::ChainActive().Tip();
        const bool caughtUpToKnownHeaders = (tip != nullptr) &&
            (pindexBestHeader == nullptr || tip->nHeight >= pindexBestHeader->nHeight);

        if (caughtUpToKnownHeaders && HasZiravonDirectLinkHandshake(request)) {
            return;
        }

        throw JSONRPCError(RPC_CLIENT_IN_INITIAL_DOWNLOAD, PACKAGE_NAME " is in initial sync and waiting for blocks...");
    }
}

#endif // BITCOIN_RPC_ZIRAVON_LINK_H
