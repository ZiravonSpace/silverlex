// Copyright (c) 2018-2020 The Bitcoin Core developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#include <interfaces/node.h>

#include <addrdb.h>
#include <arith_uint256.h>
#include <banman.h>
#include <chain.h>
#include <chainparams.h>
#include <consensus/validation.h>
#include <index/txindex.h>
#include <init.h>
#include <interfaces/chain.h>
#include <interfaces/handler.h>
#include <interfaces/wallet.h>
#include <key_io.h>
#include <logging.h>
#include <miner.h>
#include <net.h>
#include <net_processing.h>
#include <netaddress.h>
#include <netbase.h>
#include <node/context.h>
#include <node/ui_interface.h>
#include <policy/feerate.h>
#include <policy/fees.h>
#include <policy/policy.h>
#include <policy/settings.h>
#include <pow.h>
#include <primitives/block.h>
#include <rpc/blockchain.h>
#include <rpc/server.h>
#include <script/standard.h>
#include <shutdown.h>
#include <support/allocators/secure.h>
#include <sync.h>
#include <timedata.h>
#include <txmempool.h>
#include <uint256.h>
#include <util/check.h>
#include <util/ref.h>
#include <util/strencodings.h>
#include <util/system.h>
#include <util/translation.h>
#include <validation.h>
#include <warnings.h>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <limits>

#if defined(HAVE_CONFIG_H)
#include <config/bitcoin-config.h>
#endif

#include <univalue.h>

#include <boost/signals2/signal.hpp>

namespace interfaces {
namespace {

class NodeImpl : public Node
{
public:
    NodeImpl(NodeContext* context) { setContext(context); }
    void initLogging() override { InitLogging(*Assert(m_context->args)); }
    void initParameterInteraction() override { InitParameterInteraction(*Assert(m_context->args)); }
    bilingual_str getWarnings() override { return GetWarnings(true); }
    uint32_t getLogCategories() override { return LogInstance().GetCategoryMask(); }
    bool baseInitialize() override
    {
        return AppInitBasicSetup(gArgs) && AppInitParameterInteraction(gArgs) && AppInitSanityChecks() &&
               AppInitLockDataDirectory() && AppInitInterfaces(*m_context);
    }
    bool appInitMain(interfaces::BlockAndHeaderTipInfo* tip_info) override
    {
        return AppInitMain(m_context_ref, *m_context, tip_info);
    }
    void appShutdown() override
    {
        Interrupt(*m_context);
        Shutdown(*m_context);
    }
    void startShutdown() override
    {
        StartShutdown();
        // Stop RPC for clean shutdown if any of waitfor* commands is executed.
        if (gArgs.GetBoolArg("-server", false)) {
            InterruptRPC();
            StopRPC();
        }
    }
    bool shutdownRequested() override { return ShutdownRequested(); }
    void mapPort(bool use_upnp) override
    {
        if (use_upnp) {
            StartMapPort();
        } else {
            InterruptMapPort();
            StopMapPort();
        }
    }
    bool getProxy(Network net, proxyType& proxy_info) override { return GetProxy(net, proxy_info); }
    size_t getNodeCount(CConnman::NumConnections flags) override
    {
        return m_context->connman ? m_context->connman->GetNodeCount(flags) : 0;
    }
    bool getNodesStats(NodesStats& stats) override
    {
        stats.clear();

        if (m_context->connman) {
            std::vector<CNodeStats> stats_temp;
            m_context->connman->GetNodeStats(stats_temp);

            stats.reserve(stats_temp.size());
            for (auto& node_stats_temp : stats_temp) {
                stats.emplace_back(std::move(node_stats_temp), false, CNodeStateStats());
            }

            // Try to retrieve the CNodeStateStats for each node.
            TRY_LOCK(::cs_main, lockMain);
            if (lockMain) {
                for (auto& node_stats : stats) {
                    std::get<1>(node_stats) =
                        GetNodeStateStats(std::get<0>(node_stats).nodeid, std::get<2>(node_stats));
                }
            }
            return true;
        }
        return false;
    }
    bool getBanned(banmap_t& banmap) override
    {
        if (m_context->banman) {
            m_context->banman->GetBanned(banmap);
            return true;
        }
        return false;
    }
    bool ban(const CNetAddr& net_addr, int64_t ban_time_offset) override
    {
        if (m_context->banman) {
            m_context->banman->Ban(net_addr, ban_time_offset);
            return true;
        }
        return false;
    }
    bool unban(const CSubNet& ip) override
    {
        if (m_context->banman) {
            m_context->banman->Unban(ip);
            return true;
        }
        return false;
    }
    bool disconnectByAddress(const CNetAddr& net_addr) override
    {
        if (m_context->connman) {
            return m_context->connman->DisconnectNode(net_addr);
        }
        return false;
    }
    bool disconnectById(NodeId id) override
    {
        if (m_context->connman) {
            return m_context->connman->DisconnectNode(id);
        }
        return false;
    }
    int64_t getTotalBytesRecv() override { return m_context->connman ? m_context->connman->GetTotalBytesRecv() : 0; }
    int64_t getTotalBytesSent() override { return m_context->connman ? m_context->connman->GetTotalBytesSent() : 0; }
    size_t getMempoolSize() override { return m_context->mempool ? m_context->mempool->size() : 0; }
    size_t getMempoolDynamicUsage() override { return m_context->mempool ? m_context->mempool->DynamicMemoryUsage() : 0; }
    bool getHeaderTip(int& height, int64_t& block_time) override
    {
        LOCK(::cs_main);
        if (::pindexBestHeader) {
            height = ::pindexBestHeader->nHeight;
            block_time = ::pindexBestHeader->GetBlockTime();
            return true;
        }
        return false;
    }
    int getNumBlocks() override
    {
        LOCK(::cs_main);
        return ::ChainActive().Height();
    }
    uint256 getBestBlockHash() override
    {
        const CBlockIndex* tip = WITH_LOCK(::cs_main, return ::ChainActive().Tip());
        return tip ? tip->GetBlockHash() : Params().GenesisBlock().GetHash();
    }
    int64_t getLastBlockTime() override
    {
        LOCK(::cs_main);
        if (::ChainActive().Tip()) {
            return ::ChainActive().Tip()->GetBlockTime();
        }
        return Params().GenesisBlock().GetBlockTime(); // Genesis block's time of current network
    }
    double getVerificationProgress() override
    {
        const CBlockIndex* tip;
        {
            LOCK(::cs_main);
            tip = ::ChainActive().Tip();
        }
        return GuessVerificationProgress(Params().TxData(), tip);
    }
    bool isInitialBlockDownload() override { return ::ChainstateActive().IsInitialBlockDownload(); }
    bool isMWEBActive() override { return ::ChainstateActive().IsMWEBActive(); }
    bool getReindex() override { return ::fReindex; }
    bool getImporting() override { return ::fImporting; }
    void setNetworkActive(bool active) override
    {
        if (m_context->connman) {
            m_context->connman->SetNetworkActive(active);
        }
    }
    bool getNetworkActive() override { return m_context->connman && m_context->connman->GetNetworkActive(); }
    CFeeRate estimateSmartFee(int num_blocks, bool conservative, int* returned_target = nullptr) override
    {
        FeeCalculation fee_calc;
        CFeeRate result = ::feeEstimator.estimateSmartFee(num_blocks, &fee_calc, conservative);
        if (returned_target) {
            *returned_target = fee_calc.returnedTarget;
        }
        return result;
    }
    CFeeRate getDustRelayFee() override { return ::dustRelayFee; }
    UniValue executeRpc(const std::string& command, const UniValue& params, const std::string& uri) override
    {
        JSONRPCRequest req(m_context_ref);
        req.params = params;
        req.strMethod = command;
        req.URI = uri;
        return ::tableRPC.execute(req);
    }
    std::vector<std::string> listRpcCommands() override { return ::tableRPC.listCommands(); }
    void rpcSetTimerInterfaceIfUnset(RPCTimerInterface* iface) override { RPCSetTimerInterfaceIfUnset(iface); }
    void rpcUnsetTimerInterface(RPCTimerInterface* iface) override { RPCUnsetTimerInterface(iface); }
    bool getUnspentOutput(const OutputIndex& index, CTxOutput& output) override
    {
        LOCK(::cs_main);

        if (index.type() == typeid(mw::Hash)) {
            if (::ChainstateActive().CoinsTip().HaveCoin(index)) {
                output = CTxOutput{boost::get<mw::Hash>(index)};
                return true;
            }
        } else {
            Coin coin;
            if (::ChainstateActive().CoinsTip().GetCoin(boost::get<COutPoint>(index), coin)) {
                output = CTxOutput{boost::get<COutPoint>(index), coin.out};
                return true;
            }
        }

        return false;
    }
    WalletClient& walletClient() override
    {
        return *Assert(m_context->wallet_client);
    }
    std::unique_ptr<Handler> handleInitMessage(InitMessageFn fn) override
    {
        return MakeHandler(::uiInterface.InitMessage_connect(fn));
    }
    std::unique_ptr<Handler> handleMessageBox(MessageBoxFn fn) override
    {
        return MakeHandler(::uiInterface.ThreadSafeMessageBox_connect(fn));
    }
    std::unique_ptr<Handler> handleQuestion(QuestionFn fn) override
    {
        return MakeHandler(::uiInterface.ThreadSafeQuestion_connect(fn));
    }
    std::unique_ptr<Handler> handleShowProgress(ShowProgressFn fn) override
    {
        return MakeHandler(::uiInterface.ShowProgress_connect(fn));
    }
    std::unique_ptr<Handler> handleNotifyNumConnectionsChanged(NotifyNumConnectionsChangedFn fn) override
    {
        return MakeHandler(::uiInterface.NotifyNumConnectionsChanged_connect(fn));
    }
    std::unique_ptr<Handler> handleNotifyNetworkActiveChanged(NotifyNetworkActiveChangedFn fn) override
    {
        return MakeHandler(::uiInterface.NotifyNetworkActiveChanged_connect(fn));
    }
    std::unique_ptr<Handler> handleNotifyAlertChanged(NotifyAlertChangedFn fn) override
    {
        return MakeHandler(::uiInterface.NotifyAlertChanged_connect(fn));
    }
    std::unique_ptr<Handler> handleBannedListChanged(BannedListChangedFn fn) override
    {
        return MakeHandler(::uiInterface.BannedListChanged_connect(fn));
    }
    std::unique_ptr<Handler> handleNotifyBlockTip(NotifyBlockTipFn fn) override
    {
        return MakeHandler(::uiInterface.NotifyBlockTip_connect([fn](SynchronizationState sync_state, const CBlockIndex* block) {
            fn(sync_state, BlockTip{block->nHeight, block->GetBlockTime(), block->GetBlockHash()},
                GuessVerificationProgress(Params().TxData(), block));
        }));
    }
    std::unique_ptr<Handler> handleNotifyHeaderTip(NotifyHeaderTipFn fn) override
    {
        return MakeHandler(
            ::uiInterface.NotifyHeaderTip_connect([fn](SynchronizationState sync_state, const CBlockIndex* block) {
                fn(sync_state, BlockTip{block->nHeight, block->GetBlockTime(), block->GetBlockHash()},
                    /* verification progress is unused when a header was received */ 0);
            }));
    }
    std::unique_ptr<Handler> handleLogPrint(LogPrintFn fn) override
    {
        auto it = LogInstance().PushBackCallback(std::move(fn));
        return MakeHandler([it]() {
            LogInstance().DeleteCallback(it);
        });
    }
    double getDifficulty() override
    {
        LOCK(::cs_main);
        const CBlockIndex* tip = ::ChainActive().Tip();
        return tip ? GetDifficulty(tip) : 0.0;
    }
    double getNetworkHashPS(int lookup) override
    {
        LOCK(::cs_main);
        const CBlockIndex* pb = ::ChainActive().Tip();
        if (!pb || pb->nHeight <= 0) return 0.0;
        if (lookup <= 0) {
            lookup = pb->nHeight % Params().GetConsensus().DifficultyAdjustmentInterval() + 1;
        }
        if (lookup > pb->nHeight) {
            lookup = pb->nHeight;
        }
        const CBlockIndex* pb0 = pb;
        int64_t minTime = pb0->GetBlockTime();
        int64_t maxTime = minTime;
        for (int i = 0; i < lookup && pb0->pprev; ++i) {
            pb0 = pb0->pprev;
            const int64_t t = pb0->GetBlockTime();
            minTime = std::min(t, minTime);
            maxTime = std::max(t, maxTime);
        }
        if (minTime >= maxTime) return 0.0;
        const arith_uint256 workDiff = pb->nChainWork - pb0->nChainWork;
        return workDiff.getdouble() / static_cast<double>(maxTime - minTime);
    }
    int64_t getBlockTargetSpacing() override
    {
        return Params().GetConsensus().nPowTargetSpacing;
    }
    bool isTxIndexEnabled() override
    {
        return static_cast<bool>(g_txindex);
    }
    std::vector<RecentBlockInfo> getRecentBlocks(int count, int start_height) override
    {
        std::vector<RecentBlockInfo> rows;
        if (count <= 0) return rows;

        struct BlockSlot {
            const CBlockIndex* pindex{nullptr};
            RecentBlockInfo info;
            bool have_data{false};
        };
        std::vector<BlockSlot> slots;
        {
            LOCK(::cs_main);
            const CBlockIndex* tip = ::ChainActive().Tip();
            if (!tip) return rows;
            const CBlockIndex* cur = (start_height >= 0 && start_height <= tip->nHeight)
                ? ::ChainActive()[start_height]
                : tip;
            for (int i = 0; i < count && cur != nullptr; ++i) {
                BlockSlot slot;
                slot.pindex = cur;
                slot.have_data = (cur->nStatus & BLOCK_HAVE_DATA) != 0;
                slot.info.height = cur->nHeight;
                slot.info.hash = cur->GetBlockHash().GetHex();
                slot.info.time = cur->GetBlockTime();
                slot.info.tx_count = static_cast<int>(cur->nTx);
                slot.info.difficulty = GetDifficulty(cur);
                slot.info.median_time = cur->GetMedianTimePast();
                slot.info.version = static_cast<uint32_t>(cur->nVersion);
                slot.info.nonce = cur->nNonce;
                slot.info.bits = strprintf("%08x", cur->nBits);
                slot.info.merkle_root = cur->hashMerkleRoot.GetHex();
                slot.info.has_mweb = (cur->mweb_header != nullptr);
                if (cur->pprev) slot.info.prev_hash = cur->pprev->GetBlockHash().GetHex();
                slots.push_back(std::move(slot));
                cur = cur->pprev;
            }
        }

        const Consensus::Params& consensus = Params().GetConsensus();
        for (BlockSlot& slot : slots) {
            if (slot.have_data && slot.pindex) {
                CBlock block;
                if (ReadBlockFromDisk(block, slot.pindex, consensus)) {
                    slot.info.size_bytes = static_cast<uint64_t>(::GetSerializeSize(block, PROTOCOL_VERSION));
                    slot.info.weight = static_cast<uint64_t>(::GetBlockWeight(block));
                    slot.info.tx_count = static_cast<int>(block.vtx.size());
                }
            }
            rows.push_back(std::move(slot.info));
        }
        return rows;
    }
    bool getBlockDetails(const std::string& query_height_or_hash, RecentBlockInfo& out) override
    {
        out = RecentBlockInfo{};
        std::string trimmed = query_height_or_hash;
        trimmed.erase(trimmed.begin(), std::find_if(trimmed.begin(), trimmed.end(), [](unsigned char ch) { return !std::isspace(ch); }));
        trimmed.erase(std::find_if(trimmed.rbegin(), trimmed.rend(), [](unsigned char ch) { return !std::isspace(ch); }).base(), trimmed.end());
        if (trimmed.empty()) return false;

        const CBlockIndex* pindex = nullptr;
        bool have_data = false;
        {
            LOCK(::cs_main);
            const CBlockIndex* tip = ::ChainActive().Tip();
            if (!tip) return false;
            const bool is_num = std::all_of(trimmed.begin(), trimmed.end(), [](unsigned char ch) { return std::isdigit(ch) != 0; });
            if (is_num) {
                char* endp = nullptr;
                long long h = std::strtoll(trimmed.c_str(), &endp, 10);
                if (endp == trimmed.c_str() || *endp != '\0' || h < 0 || h > tip->nHeight) {
                    return false;
                }
                pindex = ::ChainActive()[static_cast<int>(h)];
            } else if (IsHex(trimmed) && trimmed.size() == 64) {
                pindex = ::LookupBlockIndex(uint256S(trimmed));
            } else {
                return false;
            }
            if (!pindex) return false;
            have_data = (pindex->nStatus & BLOCK_HAVE_DATA) != 0;
            out.height = pindex->nHeight;
            out.hash = pindex->GetBlockHash().GetHex();
            out.time = pindex->GetBlockTime();
            out.tx_count = static_cast<int>(pindex->nTx);
            out.difficulty = GetDifficulty(pindex);
            out.median_time = pindex->GetMedianTimePast();
            out.version = static_cast<uint32_t>(pindex->nVersion);
            out.nonce = pindex->nNonce;
            out.bits = strprintf("%08x", pindex->nBits);
            out.merkle_root = pindex->hashMerkleRoot.GetHex();
            out.has_mweb = (pindex->mweb_header != nullptr);
            if (pindex->pprev) out.prev_hash = pindex->pprev->GetBlockHash().GetHex();
            const CBlockIndex* next = tip->GetAncestor(pindex->nHeight + 1);
            if (next && next->pprev == pindex) {
                out.next_hash = next->GetBlockHash().GetHex();
            }
        }

        if (have_data && pindex) {
            CBlock block;
            if (ReadBlockFromDisk(block, pindex, Params().GetConsensus())) {
                out.size_bytes = static_cast<uint64_t>(::GetSerializeSize(block, PROTOCOL_VERSION));
                out.weight = static_cast<uint64_t>(::GetBlockWeight(block));
                out.tx_count = static_cast<int>(block.vtx.size());
                if (!block.mweb_block.IsNull()) out.has_mweb = true;
                out.txids.reserve(block.vtx.size());
                for (const auto& tx : block.vtx) {
                    if (tx) out.txids.push_back(tx->GetHash().GetHex());
                }
            }
        }
        return true;
    }
    bool getTransactionDetails(const std::string& txid_hex, ExplorerTxInfo& out, int block_height_hint) override
    {
        out = ExplorerTxInfo{};
        out.txindex_enabled = static_cast<bool>(g_txindex);

        std::string trimmed = txid_hex;
        trimmed.erase(trimmed.begin(), std::find_if(trimmed.begin(), trimmed.end(), [](unsigned char ch) { return !std::isspace(ch); }));
        trimmed.erase(std::find_if(trimmed.rbegin(), trimmed.rend(), [](unsigned char ch) { return !std::isspace(ch); }).base(), trimmed.end());
        if (!IsHex(trimmed) || trimmed.size() != 64) return false;

        const uint256 hash = uint256S(trimmed);
        uint256 hashBlock;
        CTransactionRef tx;
        if (m_context && m_context->mempool) {
            tx = m_context->mempool->get(hash);
            if (tx) out.in_mempool = true;
        }
        if (!tx && block_height_hint >= 0) {
            const CBlockIndex* pindexHint = WITH_LOCK(::cs_main, return (block_height_hint <= ::ChainActive().Height()) ? ::ChainActive()[block_height_hint] : nullptr);
            if (pindexHint) {
                tx = ::GetTransaction(pindexHint, nullptr, hash, Params().GetConsensus(), hashBlock);
            }
        }
        if (!tx) {
            tx = ::GetTransaction(nullptr, m_context ? m_context->mempool.get() : nullptr, hash, Params().GetConsensus(), hashBlock);
        }
        if (!tx) return false;

        out.found = true;
        out.txid = tx->GetHash().GetHex();
        out.wtxid = tx->GetWitnessHash().GetHex();
        out.version = tx->nVersion;
        out.locktime = tx->nLockTime;
        out.is_coinbase = tx->IsCoinBase();
        out.has_mweb = tx->HasMWEBTx() || tx->IsHogEx();
        out.size_bytes = static_cast<uint64_t>(::GetSerializeSize(*tx, PROTOCOL_VERSION));
        out.weight = static_cast<uint64_t>(::GetTransactionWeight(*tx));
        out.vsize = static_cast<uint64_t>(::GetVirtualTransactionSize(*tx));

        if (!hashBlock.IsNull()) {
            out.block_hash = hashBlock.GetHex();
            LOCK(::cs_main);
            const CBlockIndex* pindex = ::LookupBlockIndex(hashBlock);
            const CBlockIndex* tip = ::ChainActive().Tip();
            if (pindex) {
                out.block_height = pindex->nHeight;
                out.block_time = pindex->GetBlockTime();
                if (tip && ::ChainActive().Contains(pindex)) {
                    out.confirmations = tip->nHeight - pindex->nHeight + 1;
                }
            }
        }

        for (const CTxIn& txin : tx->vin) {
            ExplorerTxInfo::InputInfo inInfo;
            inInfo.is_coinbase = tx->IsCoinBase();
            if (!inInfo.is_coinbase) {
                inInfo.prev_txid = txin.prevout.hash.GetHex();
                inInfo.prev_vout = txin.prevout.n;
            }
            out.inputs.push_back(std::move(inInfo));
        }

        for (uint32_t idx = 0; idx < tx->vout.size(); ++idx) {
            const CTxOut& txout = tx->vout[idx];
            ExplorerTxInfo::OutputInfo outInfo;
            outInfo.index = idx;
            outInfo.value = txout.nValue;
            out.total_out += txout.nValue;
            CTxDestination dest;
            if (ExtractDestination(txout.scriptPubKey, dest)) {
                outInfo.address = EncodeDestination(dest);
            } else if (txout.scriptPubKey.IsUnspendable()) {
                outInfo.address = "OP_RETURN / Unspendable";
            } else {
                outInfo.address = "Script / Peg-In / Nonstandard";
            }
            out.outputs.push_back(std::move(outInfo));
        }
        return true;
    }
    std::vector<std::string> getMempoolTxids(size_t limit) override
    {
        std::vector<std::string> res;
        if (!m_context || !m_context->mempool || limit == 0) return res;
        std::vector<uint256> hashes;
        m_context->mempool->queryHashes(hashes);
        const size_t n = std::min(limit, hashes.size());
        res.reserve(n);
        for (size_t i = 0; i < n; ++i) {
            res.push_back(hashes[i].GetHex());
        }
        return res;
    }
    bool validateAddress(const std::string& address) override
    {
        return IsValidDestination(DecodeDestination(address));
    }
    bool generateOneBlockToAddress(const std::string& address, uint64_t max_tries, std::string& out_hash, std::string& out_error, uint64_t* out_hashes_tried) override
    {
        out_hash.clear();
        out_error.clear();
        if (out_hashes_tried) *out_hashes_tried = 0;
        if (!m_context || !m_context->mempool || !m_context->chainman) {
            out_error = "Node context is not initialized.";
            return false;
        }
        if (ShutdownRequested()) {
            out_error = "Node is shutting down.";
            return false;
        }
        CTxDestination dest = DecodeDestination(address);
        if (!IsValidDestination(dest)) {
            out_error = "Invalid payout address.";
            return false;
        }
        const CScript coinbaseScript = GetScriptForDestination(dest);
        std::unique_ptr<CBlockTemplate> pblocktemplate;
        try {
            pblocktemplate = BlockAssembler(*m_context->mempool, Params()).CreateNewBlock(coinbaseScript);
        } catch (const std::exception& e) {
            out_error = e.what();
            return false;
        }
        if (!pblocktemplate) {
            out_error = "Could not assemble new block template.";
            return false;
        }

        CBlock& block = pblocktemplate->block;
        const uint256 prevHash = block.hashPrevBlock;
        {
            static Mutex g_miner_nonce_mutex;
            static unsigned int s_extra_nonce = 0;
            LOCK2(g_miner_nonce_mutex, ::cs_main);
            ::IncrementExtraNonce(&block, ::ChainActive().Tip(), s_extra_nonce);
        }
        const Consensus::Params& consensus = Params().GetConsensus();
        uint64_t tries = 0;
        while (tries < max_tries && block.nNonce < std::numeric_limits<uint32_t>::max() && !ShutdownRequested()) {
            if (CheckProofOfWork(block.GetPoWHash(), block.nBits, consensus)) {
                std::shared_ptr<const CBlock> shared_pblock = std::make_shared<const CBlock>(block);
                if (!m_context->chainman->ProcessNewBlock(Params(), shared_pblock, true, nullptr)) {
                    out_error = "Block candidate was rejected by validation.";
                    if (out_hashes_tried) *out_hashes_tried = tries + 1;
                    return false;
                }
                out_hash = block.GetHash().GetHex();
                if (out_hashes_tried) *out_hashes_tried = tries + 1;
                return true;
            }
            ++block.nNonce;
            ++tries;
            if ((tries & 0x3FFFU) == 0) {
                LOCK(::cs_main);
                const CBlockIndex* tip = ::ChainActive().Tip();
                if (tip && tip->GetBlockHash() != prevHash) {
                    break;
                }
            }
        }
        if (out_hashes_tried) *out_hashes_tried = tries;
        return false;
    }
    NodeContext* context() override { return m_context; }
    void setContext(NodeContext* context) override
    {
        m_context = context;
        if (context) {
            m_context_ref.Set(*context);
        } else {
            m_context_ref.Clear();
        }
    }
    NodeContext* m_context{nullptr};
    util::Ref m_context_ref;
};

} // namespace

std::unique_ptr<Node> MakeNode(NodeContext* context) { return MakeUnique<NodeImpl>(context); }

} // namespace interfaces
