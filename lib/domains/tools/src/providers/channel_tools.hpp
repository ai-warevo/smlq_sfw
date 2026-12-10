/** @file channel_tools.hpp make_*_tool — the five v1 tools, one provider each, over the channel's read side */

#ifndef TOOLS_SRC_PROVIDERS_CHANNEL_TOOLS_HPP
#define TOOLS_SRC_PROVIDERS_CHANNEL_TOOLS_HPP

/* The first five tools and the only ones this phase ships: four reads over `core::channel::IChannelQueries` and one
   expressive action, which is a command on the bus rather than a query because a reaction changes Telegram's state.
   Each is its own provider file, so a phase that adds a tool adds a file and one line in the factory — never a branch
   in an existing tool. What they share is here: the query seam they read through and the bus the one action publishes
   on, both injected, so `domains/tools` names no TDLib type and reaches no chat outside one it was handed. */

#include "core/channel/queries.hpp"
#include "providers/tool_provider.hpp"

#include <aw/tobus/event_bus.hpp>

#include <memory>

namespace aw::smlq_sfw::tools {

/* The main chat list, at most `kMaxChats`, as the model reads it. */
[[nodiscard]] std::unique_ptr<IToolProvider>
make_list_chats_tool(std::shared_ptr<core::channel::IChannelQueries> queries);

/* The messages around the turn's own message, at most `kMaxMessages` on each side. */
[[nodiscard]] std::unique_ptr<IToolProvider>
make_view_messages_around_tool(std::shared_ptr<core::channel::IChannelQueries> queries);

/* A text search inside the triggering chat, at most `kMaxMessages`. */
[[nodiscard]] std::unique_ptr<IToolProvider>
make_search_messages_tool(std::shared_ptr<core::channel::IChannelQueries> queries);

/* A search over chat titles, at most `kMaxSearchedChats`, answered as titles and metadata and never a message. */
[[nodiscard]] std::unique_ptr<IToolProvider>
make_search_chats_tool(std::shared_ptr<core::channel::IChannelQueries> queries);

/* One reaction on the turn's own message. It reads the chat's available reactions first — so a refusal is the model's
   to read — and then publishes one command: the channel is the only thing that sends it. */
[[nodiscard]] std::unique_ptr<IToolProvider>
make_reaction_tool(std::shared_ptr<aw::tobus::IEventBus> bus, std::shared_ptr<core::channel::IChannelQueries> queries);

} // namespace aw::smlq_sfw::tools

#endif // TOOLS_SRC_PROVIDERS_CHANNEL_TOOLS_HPP
