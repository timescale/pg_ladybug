/* Tests for timescaledb-namedata */

typedef unsigned long size_t;

#define NAMEDATALEN 64
#define NAME_LEN NAMEDATALEN
#define VERSION_LEN (NAMEDATALEN + 1)
#define NameStr(name) ((name).data)
#define LOG(x) use(x)

typedef struct nameData
{
	char data[NAMEDATALEN];
} NameData;
typedef NameData *Name;

size_t strlcpy(char *dst, const char *src, size_t siz);
void *memcpy(void *dst, const void *src, size_t n);
void use(const char *s);

typedef struct Wrong
{
	char name[NAMEDATALEN]; /* expect: timescaledb-namedata */
	char alias[NAME_LEN]; /* expect: timescaledb-namedata */
} Wrong;

typedef struct Allowed
{
	NameData name;
	char version[VERSION_LEN];
	char fixed[64];
	int numbers[NAMEDATALEN];
} Allowed;

void
copies(char *dst, const char *src, NameData *nd, Allowed *a)
{
	char buf[NAMEDATALEN];

	strlcpy(dst, src, NAMEDATALEN); /* expect: timescaledb-namedata */
	strlcpy(buf, src, NAME_LEN); /* expect: timescaledb-namedata */
	memcpy(dst, src, NAMEDATALEN); /* expect: timescaledb-namedata */
	memcpy(nd, src, NAMEDATALEN); /* expect: timescaledb-namedata */

	strlcpy(NameStr(*nd), src, NAMEDATALEN);
	strlcpy(a->version, src, VERSION_LEN);
	strlcpy(dst, src, 64);
	memcpy(dst, src, VERSION_LEN);
	memcpy(dst, src, sizeof(NameData));
}

void
data_member(NameData nd, NameData *pnd, Name name)
{
	use(nd.data); /* expect: timescaledb-namedata */
	use(pnd->data); /* expect: timescaledb-namedata */
	use(name->data); /* expect: timescaledb-namedata */

	use(NameStr(nd));
	use(NameStr(*pnd));
	use(NameStr(*name));

	LOG(nd.data); /* expect: timescaledb-namedata */
	LOG(name->data); /* expect: timescaledb-namedata */
	LOG(NameStr(nd));
	LOG(NameStr(*name));
}
