int scsc_mx_list_services(struct scsc_mx *mx, char *buf, const size_t bufsz);
int scsc_mx_service_claim(enum CLAIM_TYPE claim_type);
int scsc_mx_service_release(enum CLAIM_TYPE claim_type);
