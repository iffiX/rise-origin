// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RS_WORLD_SESSION_ACCESS_H
#define RS_WORLD_SESSION_ACCESS_H

#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <shared_mutex>
#include <string>
#include <typeindex>
#include <unordered_map>
#include <utility>
#include <vector>

#include "rise_origin/core/rs_world_controller.h"
#include "rise_origin/core/rs_world_handle.h"
#include "rise_origin/utils/rs_def.h"

namespace rise {

class RS_WorldSession;

/**
 * @brief Capability scope for a session component.
 * @details OWNED is the default sandbox: read anything, modify only what this component created.
 * FULL grants read and write over the whole world, including objects others create at any time.
 */
RS_ENUM(
    RSE_WorldSessionScope,
    unsigned int,
    (RSE_WORLD_SESSION_SCOPE_OWNED, 0),
    (RSE_WORLD_SESSION_SCOPE_FULL, 1)
)

/**
 * @brief Kind of characterization a session ownership row is about.
 */
RS_ENUM(
    RSE_WorldSessionRSCType,
    RIndex,
    (RSE_WORLD_SESSION_RSC_RESOURCE, 0),
    (RSE_WORLD_SESSION_RSC_ESSENCE, 1),
    (RSE_WORLD_SESSION_RSC_ENTITY, 2),
    (RSE_WORLD_SESSION_RSC_RECORD, 3),
    (RSE_WORLD_SESSION_RSC_SIGNAL, 4),
    (RSE_WORLD_SESSION_RSC_RECORDER, 5),
    (RSE_WORLD_SESSION_RSC_CONTROLLER, 6)
)

/**
 * @brief Channel name for a broker message; the empty string is the broadcast channel.
 */
inline const std::string RS_WORLD_SESSION_BROADCAST{};

/**
 * @brief In-process, zero-copy, type-and-channel keyed publish/subscribe bus for cross-component
 * coordination.
 * @details A message is a plain struct delivered as shared_ptr<const T>; publish enqueues a
 * small envelope into every matching subscriber's queue, and the subscriber drains it on its own
 * thread. The broker is template based, so it lives entirely in this header.
 */
class RS_WorldSessionMessageBroker {
   private:
    // Internal types first: the public Subscription names them in its data members, and a member
    // declaration is not a complete-class context, so they must precede it lexically.
    struct Key {
        std::type_index type;
        std::string channel;
        bool operator==(const Key &other) const {
            return type == other.type && channel == other.channel;
        }
    };
    struct KeyHash {
        RSize operator()(const Key &key) const {
            return std::hash<std::type_index>{}(key.type) ^
                   (std::hash<std::string>{}(key.channel) << 1);
        }
    };
    // The type-erased, zero-copy envelope that travels the bus: a type tag plus the message.
    struct MessageEnvelope {
        std::type_index type = std::type_index(typeid(void));
        std::shared_ptr<const void> message;
    };
    // Per-subscriber multi-producer queue of envelopes.
    class SessionQueue {
       public:
        explicit SessionQueue(RSize max_size) : _max_size(max_size) {}

        void push(MessageEnvelope envelope) {
            std::scoped_lock lock(_mutex);
            if (_max_size != 0 && _queue.size() >= _max_size) _queue.pop_front();
            _queue.push_back(std::move(envelope));
        }
        bool pop(MessageEnvelope &out) {
            std::scoped_lock lock(_mutex);
            if (_queue.empty()) return false;
            out = std::move(_queue.front());
            _queue.pop_front();
            return true;
        }

       private:
        RSize _max_size;
        std::mutex _mutex;
        std::deque<MessageEnvelope> _queue;
    };

   public:
    /**
     * @brief RAII subscription handle. The owner drains it on its own thread to receive messages
     * and unsubscribes on destruction.
     */
    class Subscription {
       public:
        Subscription() = default;
        Subscription(Subscription &&other) noexcept { _moveFrom(other); }
        Subscription &operator=(Subscription &&other) noexcept {
            if (this != &other) {
                reset();
                _moveFrom(other);
            }
            return *this;
        }
        Subscription(const Subscription &) = delete;
        Subscription &operator=(const Subscription &) = delete;
        ~Subscription() { reset(); }

        /**
         * @brief Dispatch every queued message to the callback. Call from the subscriber's thread.
         */
        void drain() {
            if (!_queue) return;
            MessageEnvelope envelope;
            while (_queue->pop(envelope)) _dispatch(envelope);
        }

        /**
         * @brief Unsubscribe and release the queue.
         */
        void reset() {
            if (_broker) _broker->_unsubscribe(_key, _id);
            _broker = nullptr;
            _queue = nullptr;
            _dispatch = nullptr;
        }

       private:
        friend class RS_WorldSessionMessageBroker;
        Subscription(
            RS_WorldSessionMessageBroker *broker,
            Key key,
            RIndex id,
            std::shared_ptr<SessionQueue> queue,
            std::function<void(const MessageEnvelope &)> dispatch
        )
            : _broker(broker),
              _key(std::move(key)),
              _id(id),
              _queue(std::move(queue)),
              _dispatch(std::move(dispatch)) {}

        void _moveFrom(Subscription &other) {
            _broker = other._broker;
            _key = other._key;
            _id = other._id;
            _queue = std::move(other._queue);
            _dispatch = std::move(other._dispatch);
            other._broker = nullptr;
        }

        RS_WorldSessionMessageBroker *_broker = nullptr;
        Key _key{std::type_index(typeid(void)), {}};
        RIndex _id = RS_NULL_INDEX;
        std::shared_ptr<SessionQueue> _queue;
        std::function<void(const MessageEnvelope &)> _dispatch;
    };

    /**
     * @brief Publish a message to every subscriber registered on (T, channel).
     */
    template <typename T>
    void publish(const std::string &channel, std::shared_ptr<const T> message) {
        Key key{std::type_index(typeid(T)), channel};
        std::shared_lock lock(_registry_mutex);
        auto found = _queues.find(key);
        if (found == _queues.end()) return;
        for (auto &[id, queue] : found->second) {
            queue->push(
                {std::type_index(typeid(T)), std::static_pointer_cast<const void>(message)}
            );
        }
    }

    /**
     * @brief Subscribe a typed callback to (T, channel); returns an RAII subscription.
     */
    template <typename T>
    Subscription subscribe(
        const std::string &channel,
        std::function<void(std::shared_ptr<const T>)> callback,
        RSize max_queue_size = 10
    ) {
        Key key{std::type_index(typeid(T)), channel};
        auto queue = std::make_shared<SessionQueue>(max_queue_size);
        RIndex id;
        {
            std::unique_lock lock(_registry_mutex);
            id = _next_id++;
            _queues[key][id] = queue;
        }
        auto dispatch = [callback = std::move(callback)](const MessageEnvelope &envelope) {
            callback(std::static_pointer_cast<const T>(envelope.message));
        };
        return Subscription(this, std::move(key), id, std::move(queue), std::move(dispatch));
    }

   private:
    std::shared_mutex _registry_mutex;
    std::unordered_map<Key, std::unordered_map<RIndex, std::shared_ptr<SessionQueue>>, KeyHash>
        _queues;
    RIndex _next_id = 0;

    void _unsubscribe(const Key &key, RIndex id) {
        std::unique_lock lock(_registry_mutex);
        if (auto found = _queues.find(key); found != _queues.end()) found->second.erase(id);
    }
};

/**
 * @brief What a component reaches during a step: its handle, this step's controllers, and the
 * broker.
 */
class RS_WorldSessionAccess {
   public:
    RS_WorldSessionAccess(
        RS_WorldSession *session,
        std::shared_ptr<RS_WorldHandle> handle,
        std::string component_name,
        RSE_WorldSessionScope scope,
        std::vector<RS_WorldController> &controllers,
        RS_WorldSessionMessageBroker &broker
    );

    /**
     * @brief The handle for this component.
     */
    [[nodiscard]] std::shared_ptr<RS_WorldHandle> handle() const { return _handle; }

    /**
     * @brief The component's scope over the world.
     */
    [[nodiscard]] RSE_WorldSessionScope scope() const { return _scope; }

    /**
     * @brief This step's controllers that this component owns.
     */
    [[nodiscard]] std::vector<std::reference_wrapper<RS_WorldController>> controllers();

    /**
     * @brief The named controller this component owns, for this step.
     * @throws RS_InvalidAccessException when this component does not own the controller, and when
     *         it does but the controller is absent from this step.
     */
    RS_WorldController &controller(const std::string &name);

    /**
     * @brief Publish a message on the cross-component broker.
     */
    template <typename T>
    void publish(const std::string &channel, std::shared_ptr<const T> message) {
        _broker.get().publish(channel, std::move(message));
    }

    /**
     * @brief Subscribe to cross-component messages on the broker.
     */
    template <typename T>
    RS_WorldSessionMessageBroker::Subscription subscribe(
        const std::string &channel,
        std::function<void(std::shared_ptr<const T>)> callback,
        RSize max_queue_size = 10
    ) {
        return _broker.get().subscribe<T>(channel, std::move(callback), max_queue_size);
    }

   protected:
    /// The session answering what this component owns.
    RS_WorldSession *_session;

    /// The handle for this component.
    std::shared_ptr<RS_WorldHandle> _handle;

    /// The component this access speaks for.
    std::string _component_name;

    /// The component's scope over the world.
    RSE_WorldSessionScope _scope;

    /// This step's controllers.
    std::reference_wrapper<std::vector<RS_WorldController>> _controllers;

    /// The cross-component bus.
    std::reference_wrapper<RS_WorldSessionMessageBroker> _broker;

    /**
     * @brief Whether this component owns the named controller.
     */
    [[nodiscard]] bool _hasController(const std::string &name) const;
};

}  // namespace rise

#endif  // RS_WORLD_SESSION_ACCESS_H
