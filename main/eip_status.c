/* Publishes OpENer state to the serial task. CMakeLists.txt wraps three OpENer
 * callbacks at link time, so the submodule stays unmodified.
 */
#include <pthread.h>
#include <string.h>
#include "esp_timer.h"
#include "generic_networkhandler.h"
#include "cipconnectionobject.h"
#include "cipidentity.h"
#include "cipmessagerouter.h"
#include "appcontype.h"
#include "eip_status.h"

enum { FORWARD_OPEN = 0x54, LARGE_FORWARD_OPEN = 0x5b, FORWARD_CLOSE = 0x4e };

extern int g_registered_sessions[OPENER_NUMBER_OF_SUPPORTED_SESSIONS];
extern CipMessageRouterRequest g_message_router_request;

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static eip_status status;
static eip_event events[EIP_MAX_EVENTS];

static uint32_t now_ms(void) { return esp_timer_get_time() / 1000; }

static void add_event(eip_event event) {
    event.number = ++status.last_event;
    event.time_ms = now_ms();
    events[event.number % EIP_MAX_EVENTS] = event;
}

EipStatus __real_NotifyMessageRouter(EipUint8 *data, int length, CipMessageRouterResponse *response,
                                     const struct sockaddr *originator, const CipSessionHandle session);
EipStatus __wrap_NotifyMessageRouter(EipUint8 *data, int length, CipMessageRouterResponse *response,
                                     const struct sockaddr *originator, const CipSessionHandle session) {
    const EipStatus result = __real_NotifyMessageRouter(data, length, response, originator, session);
    const uint8_t service = response->reply_service & 0x7f;
    const bool open = service == FORWARD_OPEN || service == LARGE_FORWARD_OPEN;
    const bool failed = response->general_status != 0;

    pthread_mutex_lock(&lock);
    ++status.requests;
    if (failed) ++status.errors;
    if (open) ++*(failed ? &status.open_failures : &status.opens);
    if (service == FORWARD_CLOSE && !failed) ++status.closes;
    if (failed || open || service == FORWARD_CLOSE) {
        eip_event event = {.kind = EIP_REPLY, .service = service, .general = response->general_status,
                           .class_id = g_message_router_request.request_path.class_id};
        if (response->size_of_additional_status) event.extended = response->additional_status[0];
        if (originator) event.ip = ((const struct sockaddr_in *)originator)->sin_addr.s_addr;
        add_event(event);
    }
    pthread_mutex_unlock(&lock);
    return result;
}

void __real_CheckIoConnectionEvent(unsigned out, unsigned in, IoConnectionEvent event);
void __wrap_CheckIoConnectionEvent(unsigned out, unsigned in, IoConnectionEvent event) {
    pthread_mutex_lock(&lock);
    if (event == kIoConnectionEventTimedOut) ++status.timeouts;
    add_event((eip_event){.kind = event == kIoConnectionEventOpened ? EIP_IO_OPENED :
                                  event == kIoConnectionEventTimedOut ? EIP_IO_TIMED_OUT : EIP_IO_CLOSED,
                          .class_id = out});
    pthread_mutex_unlock(&lock);
    __real_CheckIoConnectionEvent(out, in, event);
}

void __real_RunIdleChanged(EipUint32 value);
void __wrap_RunIdleChanged(EipUint32 value) {
    pthread_mutex_lock(&lock);
    status.run_idle = value;
    status.run_idle_received = true;
    pthread_mutex_unlock(&lock);
    __real_RunIdleChanged(value);
}

static void copy_connection(eip_connection *to, const CipConnectionObject *from) {
    *to = (eip_connection){
        .type = ConnectionObjectGetInstanceType(from),
        .state = ConnectionObjectGetState(from),
        .transport_class = from->transport_class_trigger & 0x0f,
        .multiplier = from->connection_timeout_multiplier,
        .multicast = ConnectionObjectGetTToOConnectionType(from) == kConnectionObjectConnectionTypeMulticast,
        .ip = from->originator_address.sin_addr.s_addr,
        .vendor = from->originator_vendor_id,
        .serial = from->connection_serial_number,
        .consumed_instance = from->consumed_path.instance_id,
        .produced_instance = from->produced_path.instance_id,
        .originator_serial = from->originator_serial_number,
        .o_to_t_id = from->cip_consumed_connection_id,
        .t_to_o_id = from->cip_produced_connection_id,
        .o_to_t_rpi = from->o_to_t_requested_packet_interval,
        .t_to_o_rpi = from->t_to_o_requested_packet_interval,
        .received_sequence = from->eip_level_sequence_count_consuming,
        .sent_sequence = from->eip_level_sequence_count_producing,
        .watchdog_ms = from->inactivity_watchdog_timer,
    };
}

void eip_status_update(void) {
    const uint32_t now = now_ms();
    if (now - status.time_ms < 50) return;
    pthread_mutex_lock(&lock);
    status.time_ms = now;
    status.status = g_identity.status;
    status.device_state = g_identity.state;
    status.sessions = 0;
    for (size_t i = 0; i < OPENER_NUMBER_OF_SUPPORTED_SESSIONS; ++i) {
        if (g_registered_sessions[i] != kEipInvalidSocket) ++status.sessions;
    }
    status.connections = 0;
    for (DoublyLinkedListNode *node = connection_list.first;
         node && status.connections < EIP_MAX_CONNECTIONS; node = node->next) {
        copy_connection(&status.connection[status.connections++], node->data);
    }
    pthread_mutex_unlock(&lock);
}

void eip_status_get(eip_status *copy) {
    pthread_mutex_lock(&lock);
    *copy = status;
    pthread_mutex_unlock(&lock);
}

bool eip_event_get(uint32_t number, eip_event *copy) {
    pthread_mutex_lock(&lock);
    *copy = events[number % EIP_MAX_EVENTS];
    pthread_mutex_unlock(&lock);
    return number && copy->number == number;
}
