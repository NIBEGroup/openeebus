# The DNS-SD packet layer of the mDNS browser that talks raw mDNS packets (the lwIP backend)
set(MDNS_DNS_SOURCES
  ${CMAKE_CURRENT_LIST_DIR}/mdns_dns_response.c
  ${CMAKE_CURRENT_LIST_DIR}/mdns_dns_name.c
  ${CMAKE_CURRENT_LIST_DIR}/mdns_dns_query.c
  ${CMAKE_CURRENT_LIST_DIR}/mdns_dns_question.c
  ${CMAKE_CURRENT_LIST_DIR}/mdns_dns_record_iterator.c
  ${CMAKE_CURRENT_LIST_DIR}/mdns_dns_service.c
  ${CMAKE_CURRENT_LIST_DIR}/mdns_dns_service_container.c
  ${CMAKE_CURRENT_LIST_DIR}/mdns_dns_writer.c
)

set(MDNS_DNS_HEADERS
  ${CMAKE_CURRENT_LIST_DIR}/mdns_dns_wire.h
  ${CMAKE_CURRENT_LIST_DIR}/mdns_dns_writer.h
  ${CMAKE_CURRENT_LIST_DIR}/mdns_dns_response.h
  ${CMAKE_CURRENT_LIST_DIR}/mdns_dns_name.h
  ${CMAKE_CURRENT_LIST_DIR}/mdns_dns_query.h
  ${CMAKE_CURRENT_LIST_DIR}/mdns_dns_question.h
  ${CMAKE_CURRENT_LIST_DIR}/mdns_dns_record_iterator.h
  ${CMAKE_CURRENT_LIST_DIR}/mdns_dns_service.h
  ${CMAKE_CURRENT_LIST_DIR}/mdns_dns_service_container.h
)
