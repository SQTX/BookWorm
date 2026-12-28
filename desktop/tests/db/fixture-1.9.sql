--
-- PostgreSQL database dump
--

\restrict VfNdjEfxOYbxgbnWzrHxh2euWbTXOvoUbBoHNhCmJQ3zNMiySZRDgeav2srzRda

-- Dumped from database version 16.16 (Homebrew)
-- Dumped by pg_dump version 16.16 (Homebrew)

SET statement_timeout = 0;
SET lock_timeout = 0;
SET idle_in_transaction_session_timeout = 0;
SET client_encoding = 'UTF8';
SET standard_conforming_strings = on;
SELECT pg_catalog.set_config('search_path', '', false);
SET check_function_bodies = false;
SET xmloption = content;
SET client_min_messages = warning;
SET row_security = off;

--
-- Name: touch_updated_at(); Type: FUNCTION; Schema: public; Owner: -
--

CREATE FUNCTION public.touch_updated_at() RETURNS trigger
    LANGUAGE plpgsql
    AS $$ BEGIN NEW.updated_at = NOW(); RETURN NEW; END; $$;


SET default_tablespace = '';

SET default_table_access_method = heap;

--
-- Name: achievements_unlocked; Type: TABLE; Schema: public; Owner: -
--

CREATE TABLE public.achievements_unlocked (
    key character varying(64) NOT NULL,
    unlocked_at timestamp with time zone DEFAULT now() NOT NULL,
    shown_at timestamp with time zone
);


--
-- Name: book_loans; Type: TABLE; Schema: public; Owner: -
--

CREATE TABLE public.book_loans (
    id integer NOT NULL,
    book_id integer NOT NULL,
    direction character varying(16) NOT NULL,
    counterparty character varying(256) NOT NULL,
    loaned_on date DEFAULT CURRENT_DATE NOT NULL,
    returned_on date,
    note text,
    created_at timestamp with time zone DEFAULT now() NOT NULL,
    CONSTRAINT book_loans_direction_check CHECK (((direction)::text = ANY ((ARRAY['lent'::character varying, 'borrowed'::character varying])::text[])))
);


--
-- Name: book_loans_id_seq; Type: SEQUENCE; Schema: public; Owner: -
--

CREATE SEQUENCE public.book_loans_id_seq
    AS integer
    START WITH 1
    INCREMENT BY 1
    NO MINVALUE
    NO MAXVALUE
    CACHE 1;


--
-- Name: book_loans_id_seq; Type: SEQUENCE OWNED BY; Schema: public; Owner: -
--

ALTER SEQUENCE public.book_loans_id_seq OWNED BY public.book_loans.id;


--
-- Name: book_tags; Type: TABLE; Schema: public; Owner: -
--

CREATE TABLE public.book_tags (
    book_id integer NOT NULL,
    tag_id integer NOT NULL
);


--
-- Name: books; Type: TABLE; Schema: public; Owner: -
--

CREATE TABLE public.books (
    id integer NOT NULL,
    title character varying(512) NOT NULL,
    author character varying(512) NOT NULL,
    genre character varying(128),
    page_count integer DEFAULT 0,
    start_date date,
    end_date date,
    rating smallint,
    status character varying(16) DEFAULT 'planned'::character varying NOT NULL,
    notes text,
    isbn character varying(20),
    publisher character varying(256),
    publication_year smallint,
    language character varying(64) DEFAULT 'English'::character varying,
    cover_image_path character varying(1024),
    created_at timestamp with time zone DEFAULT now(),
    updated_at timestamp with time zone DEFAULT now() NOT NULL,
    item_type character varying(32) DEFAULT 'book'::character varying,
    is_non_fiction boolean DEFAULT false,
    current_page integer DEFAULT 0,
    series character varying(256),
    publication_date date,
    summary text,
    review text,
    audio_mode character varying(32) DEFAULT 'none'::character varying,
    is_priority boolean DEFAULT false,
    read_count integer DEFAULT 0 NOT NULL,
    cover_hash character(64),
    uuid uuid DEFAULT gen_random_uuid() NOT NULL,
    client_updated_at timestamp with time zone DEFAULT now() NOT NULL,
    CONSTRAINT books_rating_check CHECK (((rating >= 1) AND (rating <= 6))),
    CONSTRAINT books_status_check CHECK (((status)::text = ANY ((ARRAY['reading'::character varying, 'read'::character varying, 'planned'::character varying, 'abandoned'::character varying])::text[])))
);


--
-- Name: books_id_seq; Type: SEQUENCE; Schema: public; Owner: -
--

CREATE SEQUENCE public.books_id_seq
    AS integer
    START WITH 1
    INCREMENT BY 1
    NO MINVALUE
    NO MAXVALUE
    CACHE 1;


--
-- Name: books_id_seq; Type: SEQUENCE OWNED BY; Schema: public; Owner: -
--

ALTER SEQUENCE public.books_id_seq OWNED BY public.books.id;


--
-- Name: challenges; Type: TABLE; Schema: public; Owner: -
--

CREATE TABLE public.challenges (
    id integer NOT NULL,
    name character varying(256) NOT NULL,
    target_books integer DEFAULT 1 NOT NULL,
    deadline date NOT NULL,
    created_at timestamp with time zone DEFAULT now(),
    metric character varying(24) DEFAULT 'books'::character varying NOT NULL,
    target_value integer DEFAULT 1 NOT NULL,
    period_unit character varying(12) DEFAULT 'custom'::character varying,
    period_count integer DEFAULT 0,
    uuid uuid DEFAULT gen_random_uuid() NOT NULL,
    updated_at timestamp with time zone DEFAULT now() NOT NULL,
    client_updated_at timestamp with time zone DEFAULT now() NOT NULL
);


--
-- Name: challenges_id_seq; Type: SEQUENCE; Schema: public; Owner: -
--

CREATE SEQUENCE public.challenges_id_seq
    AS integer
    START WITH 1
    INCREMENT BY 1
    NO MINVALUE
    NO MAXVALUE
    CACHE 1;


--
-- Name: challenges_id_seq; Type: SEQUENCE OWNED BY; Schema: public; Owner: -
--

ALTER SEQUENCE public.challenges_id_seq OWNED BY public.challenges.id;


--
-- Name: favorite_quotes; Type: TABLE; Schema: public; Owner: -
--

CREATE TABLE public.favorite_quotes (
    id integer NOT NULL,
    book_id integer NOT NULL,
    quote text NOT NULL,
    page integer,
    uuid uuid DEFAULT gen_random_uuid() NOT NULL,
    updated_at timestamp with time zone DEFAULT now() NOT NULL,
    client_updated_at timestamp with time zone DEFAULT now() NOT NULL
);


--
-- Name: favorite_quotes_id_seq; Type: SEQUENCE; Schema: public; Owner: -
--

CREATE SEQUENCE public.favorite_quotes_id_seq
    AS integer
    START WITH 1
    INCREMENT BY 1
    NO MINVALUE
    NO MAXVALUE
    CACHE 1;


--
-- Name: favorite_quotes_id_seq; Type: SEQUENCE OWNED BY; Schema: public; Owner: -
--

ALTER SEQUENCE public.favorite_quotes_id_seq OWNED BY public.favorite_quotes.id;


--
-- Name: highlights; Type: TABLE; Schema: public; Owner: -
--

CREATE TABLE public.highlights (
    id integer NOT NULL,
    book_id integer NOT NULL,
    title character varying(256) NOT NULL,
    page integer,
    note text,
    created_at timestamp with time zone DEFAULT now(),
    uuid uuid DEFAULT gen_random_uuid() NOT NULL,
    updated_at timestamp with time zone DEFAULT now() NOT NULL,
    client_updated_at timestamp with time zone DEFAULT now() NOT NULL
);


--
-- Name: highlights_id_seq; Type: SEQUENCE; Schema: public; Owner: -
--

CREATE SEQUENCE public.highlights_id_seq
    AS integer
    START WITH 1
    INCREMENT BY 1
    NO MINVALUE
    NO MAXVALUE
    CACHE 1;


--
-- Name: highlights_id_seq; Type: SEQUENCE OWNED BY; Schema: public; Owner: -
--

ALTER SEQUENCE public.highlights_id_seq OWNED BY public.highlights.id;


--
-- Name: reading_sessions; Type: TABLE; Schema: public; Owner: -
--

CREATE TABLE public.reading_sessions (
    id integer NOT NULL,
    book_id integer NOT NULL,
    session_date date NOT NULL,
    page_start integer NOT NULL,
    page_end integer NOT NULL,
    source character varying(16) DEFAULT 'manual'::character varying NOT NULL,
    created_at timestamp with time zone DEFAULT now(),
    uuid uuid DEFAULT gen_random_uuid() NOT NULL,
    updated_at timestamp with time zone DEFAULT now() NOT NULL,
    client_updated_at timestamp with time zone DEFAULT now() NOT NULL
);


--
-- Name: reading_sessions_id_seq; Type: SEQUENCE; Schema: public; Owner: -
--

CREATE SEQUENCE public.reading_sessions_id_seq
    AS integer
    START WITH 1
    INCREMENT BY 1
    NO MINVALUE
    NO MAXVALUE
    CACHE 1;


--
-- Name: reading_sessions_id_seq; Type: SEQUENCE OWNED BY; Schema: public; Owner: -
--

ALTER SEQUENCE public.reading_sessions_id_seq OWNED BY public.reading_sessions.id;


--
-- Name: sync_tombstones; Type: TABLE; Schema: public; Owner: -
--

CREATE TABLE public.sync_tombstones (
    id integer NOT NULL,
    entity character varying(32) NOT NULL,
    uuid uuid NOT NULL,
    deleted_at timestamp with time zone DEFAULT now() NOT NULL
);


--
-- Name: sync_tombstones_id_seq; Type: SEQUENCE; Schema: public; Owner: -
--

CREATE SEQUENCE public.sync_tombstones_id_seq
    AS integer
    START WITH 1
    INCREMENT BY 1
    NO MINVALUE
    NO MAXVALUE
    CACHE 1;


--
-- Name: sync_tombstones_id_seq; Type: SEQUENCE OWNED BY; Schema: public; Owner: -
--

ALTER SEQUENCE public.sync_tombstones_id_seq OWNED BY public.sync_tombstones.id;


--
-- Name: tags; Type: TABLE; Schema: public; Owner: -
--

CREATE TABLE public.tags (
    id integer NOT NULL,
    name character varying(128) NOT NULL,
    color character varying(9) DEFAULT '#808080'::character varying,
    uuid uuid DEFAULT gen_random_uuid() NOT NULL,
    updated_at timestamp with time zone DEFAULT now() NOT NULL,
    client_updated_at timestamp with time zone DEFAULT now() NOT NULL
);


--
-- Name: tags_id_seq; Type: SEQUENCE; Schema: public; Owner: -
--

CREATE SEQUENCE public.tags_id_seq
    AS integer
    START WITH 1
    INCREMENT BY 1
    NO MINVALUE
    NO MAXVALUE
    CACHE 1;


--
-- Name: tags_id_seq; Type: SEQUENCE OWNED BY; Schema: public; Owner: -
--

ALTER SEQUENCE public.tags_id_seq OWNED BY public.tags.id;


--
-- Name: book_loans id; Type: DEFAULT; Schema: public; Owner: -
--

ALTER TABLE ONLY public.book_loans ALTER COLUMN id SET DEFAULT nextval('public.book_loans_id_seq'::regclass);


--
-- Name: books id; Type: DEFAULT; Schema: public; Owner: -
--

ALTER TABLE ONLY public.books ALTER COLUMN id SET DEFAULT nextval('public.books_id_seq'::regclass);


--
-- Name: challenges id; Type: DEFAULT; Schema: public; Owner: -
--

ALTER TABLE ONLY public.challenges ALTER COLUMN id SET DEFAULT nextval('public.challenges_id_seq'::regclass);


--
-- Name: favorite_quotes id; Type: DEFAULT; Schema: public; Owner: -
--

ALTER TABLE ONLY public.favorite_quotes ALTER COLUMN id SET DEFAULT nextval('public.favorite_quotes_id_seq'::regclass);


--
-- Name: highlights id; Type: DEFAULT; Schema: public; Owner: -
--

ALTER TABLE ONLY public.highlights ALTER COLUMN id SET DEFAULT nextval('public.highlights_id_seq'::regclass);


--
-- Name: reading_sessions id; Type: DEFAULT; Schema: public; Owner: -
--

ALTER TABLE ONLY public.reading_sessions ALTER COLUMN id SET DEFAULT nextval('public.reading_sessions_id_seq'::regclass);


--
-- Name: sync_tombstones id; Type: DEFAULT; Schema: public; Owner: -
--

ALTER TABLE ONLY public.sync_tombstones ALTER COLUMN id SET DEFAULT nextval('public.sync_tombstones_id_seq'::regclass);


--
-- Name: tags id; Type: DEFAULT; Schema: public; Owner: -
--

ALTER TABLE ONLY public.tags ALTER COLUMN id SET DEFAULT nextval('public.tags_id_seq'::regclass);


--
-- Data for Name: achievements_unlocked; Type: TABLE DATA; Schema: public; Owner: -
--

COPY public.achievements_unlocked (key, unlocked_at, shown_at) FROM stdin;
library_10	2025-02-02 20:20:21.345678+01	2025-02-03 08:00:00.111222+01
library_25	2025-02-02 20:20:21.345678+01	2025-02-03 08:00:00.111222+01
read_1	2025-02-02 20:20:21.345678+01	2025-02-03 08:00:00.111222+01
read_10	2025-02-02 20:20:21.345678+01	2025-02-03 08:00:00.111222+01
read_25	2025-02-02 20:20:21.345678+01	2025-02-03 08:00:00.111222+01
pages_1000	2025-02-02 20:20:21.345678+01	2025-02-03 08:00:00.111222+01
series_1	2025-02-02 20:20:21.345678+01	2025-02-03 08:00:00.111222+01
genres_5	2025-02-02 20:20:21.345678+01	2025-02-03 08:00:00.111222+01
genres_10	2025-02-02 20:20:21.345678+01	2025-02-03 08:00:00.111222+01
reread_1	2025-02-02 20:20:21.345678+01	2025-02-03 08:00:00.111222+01
notes_10	2025-02-02 20:20:21.345678+01	2025-02-03 08:00:00.111222+01
__seeded__	2025-02-02 20:20:21.345678+01	2025-02-03 08:00:00.111222+01
read_5	2026-01-01 00:59:59.25+01	\N
read_250	2024-07-07 09:07:07.070707+02	2024-07-07 09:07:08+02
\.


--
-- Data for Name: book_loans; Type: TABLE DATA; Schema: public; Owner: -
--

COPY public.book_loans (id, book_id, direction, counterparty, loaned_on, returned_on, note, created_at) FROM stdin;
1	4	lent	Alex	2024-03-01	2024-03-15	Came back\twith a bent corner\n\\N	2024-01-02 13:00:00.000001+01
2	8	borrowed	Sam	2024-01-10	2024-02-02	\N	2024-01-03 13:00:00.000001+01
3	4	lent	Łucja	2025-01-01	2025-01-01	Same day	2024-01-04 13:00:00.000001+01
4	7	lent	dom kultury	2025-02-01	2025-02-20	\N	2024-01-05 13:00:00.000001+01
5	9	lent	Zenon	2025-03-01	2025-03-11	\N	2024-01-06 13:00:00.000001+01
6	6	lent	Alex	2025-10-01	\N	\N	2024-01-07 13:00:00.000001+01
7	31	borrowed	City library	2025-11-20	\N	Due in spring	2024-01-08 13:00:00.000001+01
\.


--
-- Data for Name: book_tags; Type: TABLE DATA; Schema: public; Owner: -
--

COPY public.book_tags (book_id, tag_id) FROM stdin;
1	3
1	1
1	7
1	6
1	5
1	8
4	2
4	1
37	3
\.


--
-- Data for Name: books; Type: TABLE DATA; Schema: public; Owner: -
--

COPY public.books (id, title, author, genre, page_count, start_date, end_date, rating, status, notes, isbn, publisher, publication_year, language, cover_image_path, created_at, updated_at, item_type, is_non_fiction, current_page, series, publication_date, summary, review, audio_mode, is_priority, read_count, cover_hash, uuid, client_updated_at) FROM stdin;
3	The Return of the King	J.R.R. Tolkien	Fantasy	416	2023-02-15	2023-03-20	5	read	\N	\N	\N	\N	English	\N	2023-01-04 09:03:03.684624+01	2025-01-15 11:14:14.26487+01	book	f	416	The Lord of the Rings	\N	\N	\N	none	f	1	\N	b0000000-0000-4000-8000-000000000003	2025-01-03 13:00:00.5+01
5	Eden	Stanisław Lem	Science Fiction	270	2023-06-15	2023-07-02	4	read	\N	\N	\N	\N	English	\N	2023-01-06 09:05:05.704826+01	2025-03-30 13:29:29.012344+02	book	f	270	\N	\N	\N	\N	none	f	1	\N	b0000000-0000-4000-8000-000000000005	2025-01-06 10:35:05.622294+01
6	Dune	Frank Herbert	Science Fiction	414	2023-12-01	2023-12-31	3	read	\N	\N	\N	\N	English	\N	2023-01-07 09:06:06.714927+01	2025-01-29 11:28:28.406284+01	book	f	414	\N	\N	\N	\N	audiobook_support	f	1	\N	b0000000-0000-4000-8000-000000000006	2025-01-07 10:36:06.632395+01
7	Pride and Prejudice	Jane Austen	Romance	279	2024-01-01	2024-01-15	5	read	\N	\N	\N	\N	English	\N	2023-01-08 09:07:07.725028+01	2025-03-07 12:06:05.780021+01	book	f	279	\N	\N	\N	\N	none	f	1	\N	b0000000-0000-4000-8000-000000000007	2025-01-08 10:37:07.642496+01
8	Emma	Jane Austen	Romance	474	2024-01-16	2024-02-02	4	read	\N	\N	\N	\N	English	\N	2023-01-09 09:08:08.735129+01	2025-01-06 11:05:05.173961+01	book	f	474	\N	\N	\N	\N	none	f	1	\N	b0000000-0000-4000-8000-000000000008	2025-01-09 10:38:08.652597+01
9	Nineteen Eighty-Four	George Orwell	Dystopia, Classics	328	2024-03-01	2024-04-04	5	read	\N	\N	\N	\N	English	\N	2023-01-10 09:09:09.74523+01	2025-02-12 11:42:42.547698+01	book	f	328	\N	\N	\N	\N	none	f	1	\N	b0000000-0000-4000-8000-000000000009	2025-01-10 10:39:09.662698+01
10	Animal Farm	George Orwell	Satire	112	2024-06-20	2024-06-30	4	read	\N	\N	\N	\N	English	\N	2023-01-11 09:10:10.755331+01	2025-03-21 12:20:19.921435+01	book	f	112	\N	\N	\N	\N	audiobook	f	1	\N	b0000000-0000-4000-8000-000000000010	2025-01-11 10:40:10.672799+01
11	The Cyberiad	Stanisław Lem	Science Fiction	295	2024-08-11	2024-09-01	5	read	\N	\N	\N	\N	English	\N	2023-01-12 09:11:11.765432+01	2025-01-20 11:19:19.315375+01	book	f	295	\N	\N	\N	\N	none	f	1	\N	b0000000-0000-4000-8000-000000000011	2025-01-12 10:41:11.6829+01
12	Ender's Game	Orson Scott Card	Science Fiction	324	2025-01-01	2025-01-31	6	read	\N	\N	\N	\N	English	\N	2023-01-13 09:12:12.775533+01	2025-02-26 11:56:56.689112+01	book	f	324	\N	\N	\N	\N	none	f	1	\N	b0000000-0000-4000-8000-000000000012	2025-01-13 10:42:12.693001+01
13	Maus	Art Spiegelman	Graphic Novel	296	2025-02-20	2025-03-03	5	read	\N	\N	\N	\N	English	\N	2023-01-14 09:13:13.785634+01	2025-04-04 13:34:34.062849+02	comic	f	296	\N	\N	\N	\N	none	f	1	\N	b0000000-0000-4000-8000-000000000013	2025-01-14 10:43:13.703102+01
14	A Study in Scarlet	Arthur Conan Doyle	Crime	123	\N	2025-04-10	\N	read	\N	\N	\N	\N	English	\N	2023-01-15 09:14:14.795735+01	2025-02-03 11:33:33.456789+01	book	f	123	\N	\N	\N	\N	audiobook	f	1	\N	b0000000-0000-4000-8000-000000000014	2025-01-15 10:44:14.713203+01
15	The Hound of the Baskervilles	Arthur Conan Doyle	Crime	256	2025-04-20	2025-05-05	3	read	\N	\N	\N	\N	English	\N	2023-01-16 09:15:15.805836+01	2025-03-12 12:11:10.830526+01	book	f	256	\N	\N	\N	\N	none	f	1	\N	b0000000-0000-4000-8000-000000000015	2025-01-16 10:45:15.723304+01
16	Akira, Vol. 1	Katsuhiro Otomo	Cyberpunk	361	2025-06-01	2025-06-06	4	read	\N	\N	\N	\N	English	\N	2023-01-17 09:16:16.815937+01	2025-01-11 11:10:10.224466+01	manga	f	361	\N	\N	\N	\N	none	f	1	\N	b0000000-0000-4000-8000-000000000016	2025-01-17 10:46:16.733405+01
17	On the Electrodynamics of Moving Bodies	Albert Einstein	Physics	31	2025-07-07	2025-07-07	6	read	\N	\N	\N	\N	English	\N	2023-01-18 09:17:17.826038+01	2025-02-17 11:47:47.598203+01	article	f	31	\N	\N	\N	\N	none	f	1	\N	b0000000-0000-4000-8000-000000000017	2025-01-18 10:47:17.743506+01
18	The Meaning of Relativity	Albert Einstein	Physics	176	2025-07-10	2025-07-30	5	read	\N	\N	\N	\N	English	\N	2023-01-19 09:18:18.836139+01	2025-03-26 12:25:24.97194+01	book	f	176	\N	\N	\N	\N	none	f	1	\N	b0000000-0000-4000-8000-000000000018	2025-01-19 10:48:18.753607+01
19	Research on Radioactive Substances	Marie Curie	Chemistry	142	2025-08-01	2025-08-08	5	read	\N	\N	\N	\N	English	\N	2023-01-20 09:19:19.84624+01	2025-01-25 11:24:24.36588+01	thesis	f	142	\N	\N	\N	\N	none	f	1	\N	b0000000-0000-4000-8000-000000000019	2025-01-20 10:49:19.763708+01
20	National Geographic	National Geographic Society	Travel	130	\N	2025-09-09	2	read	\N	\N	\N	\N	English	\N	2023-01-21 09:20:20.856341+01	2025-03-03 12:02:01.739617+01	magazine	f	130	\N	\N	\N	\N	none	f	1	\N	b0000000-0000-4000-8000-000000000020	2025-01-21 10:50:20.773809+01
21	The Times	The Times	\N	48	\N	2025-10-10	1	read	\N	\N	\N	\N	English	\N	2023-01-22 09:21:21.866442+01	2025-01-02 11:01:01.133557+01	newspaper	f	48	\N	\N	\N	\N	none	f	1	\N	b0000000-0000-4000-8000-000000000021	2025-01-22 10:51:21.78391+01
22	And Then There Were None	Agatha Christie	Crime	272	2025-10-11	2025-10-20	2	read	\N	\N	\N	\N	English	\N	2023-01-23 09:22:22.876543+01	2025-02-08 11:38:38.507294+01	book	f	272	\N	\N	\N	\N	none	f	1	\N	b0000000-0000-4000-8000-000000000022	2025-01-23 10:52:22.794011+01
23	Murder on the Orient Express	Agatha Christie	Crime	256	2025-10-21	2025-10-30	1	read	\N	\N	\N	\N	English	\N	2023-01-24 09:23:23.886644+01	2025-03-17 12:16:15.881031+01	book	f	256	\N	\N	\N	\N	none	f	1	\N	b0000000-0000-4000-8000-000000000023	2025-01-24 10:53:23.804112+01
24	Ostatnie życzenie	Andrzej Sapkowski	Fantasy	332	2025-11-01	2025-11-11	5	read	\N	\N	\N	\N	English	\N	2023-01-25 09:24:24.896745+01	2025-01-16 11:15:15.274971+01	book	f	332	Wiedźmin	\N	\N	\N	none	f	1	\N	b0000000-0000-4000-8000-000000000024	2025-01-25 10:54:24.814213+01
25	The Iliad	Homer	Epic	\N	\N	\N	4	read	\N	\N	\N	\N	English	\N	2023-01-26 09:25:25.906846+01	2025-02-22 11:52:52.648708+01	book	f	0	\N	\N	\N	\N	none	f	1	\N	b0000000-0000-4000-8000-000000000025	2025-01-26 10:55:25.824314+01
26	Miecz przeznaczenia	Andrzej Sapkowski	Fantasy	343	\N	\N	\N	planned	\N	\N	\N	\N	English	\N	2023-01-27 09:26:26.916947+01	2025-03-31 13:30:30.022445+02	book	f	0	Wiedźmin	\N	\N	\N	none	f	0	\N	b0000000-0000-4000-8000-000000000026	2025-01-27 10:56:26.834415+01
27	Krew elfów	Andrzej Sapkowski	Fantasy	296	2025-11-12	\N	\N	abandoned	\N	\N	\N	\N	English	\N	2023-01-28 09:27:27.927048+01	2025-01-30 11:29:29.416385+01	book	f	30	Wiedźmin	\N	\N	\N	none	f	0	\N	b0000000-0000-4000-8000-000000000027	2025-01-28 10:57:27.844516+01
28	Finnegans Wake	James Joyce	Classics	628	2024-08-01	\N	2	abandoned	\N	\N	\N	\N	English	\N	2023-01-29 09:28:28.937149+01	2025-03-08 12:07:06.790122+01	book	f	40	\N	\N	\N	\N	none	f	0	\N	b0000000-0000-4000-8000-000000000028	2025-01-29 10:58:28.854617+01
29	English Grammar in Use	Raymond Murphy	Language	380	\N	\N	\N	planned	\N	\N	\N	\N	English	\N	2023-01-30 09:29:29.94725+01	2025-01-07 11:06:06.184062+01	workbook	f	0	\N	\N	\N	\N	none	f	0	\N	b0000000-0000-4000-8000-000000000029	2025-01-30 10:59:29.864718+01
30	The Voynich Manuscript	Unknown	\N	240	2023-06-01	\N	\N	planned	\N	\N	\N	\N	English	\N	2023-01-31 09:30:30.957351+01	2025-02-13 11:43:43.557799+01	other	f	0	\N	\N	\N	\N	none	f	0	\N	b0000000-0000-4000-8000-000000000030	2025-01-31 11:00:30.874819+01
31	War and Peace	Leo Tolstoy	Classics	1225	2024-01-29	\N	\N	reading	\N	\N	\N	\N	English	\N	2023-02-01 09:31:31.967452+01	2025-03-22 12:21:20.931536+01	book	f	300	\N	\N	\N	\N	none	f	0	\N	b0000000-0000-4000-8000-000000000031	2025-02-01 11:01:31.88492+01
32	Don Quixote	Miguel de Cervantes	Classics	992	2025-12-01	\N	\N	reading	\N	\N	\N	\N	English	\N	2023-02-02 09:32:32.977553+01	2025-01-21 11:20:20.325476+01	book	f	50	\N	\N	\N	\N	audiobook	f	0	\N	b0000000-0000-4000-8000-000000000032	2025-02-02 11:02:32.895021+01
33	Moby-Dick	Herman Melville	Classics	635	2025-09-01	\N	\N	reading	\N	\N	\N	\N	English	\N	2023-02-03 09:33:33.987654+01	2025-02-27 11:57:57.699213+01	book	f	635	\N	\N	\N	\N	none	f	0	\N	b0000000-0000-4000-8000-000000000033	2025-02-03 11:03:33.905122+01
34	Beowulf	Anonymous	\N	\N	\N	\N	\N	planned	\N	\N	\N	\N	\N	\N	2023-02-04 09:34:34.997755+01	2025-04-05 13:35:35.07295+02	book	f	0	\N	\N	\N	\N	none	f	0	\N	b0000000-0000-4000-8000-000000000034	2025-02-04 11:04:34.915223+01
38	dom z liści	Mark Z. Danielewski	Horror	709	2025-07-01	\N	\N	reading	\N	\N	\N	\N	English	\N	2023-02-08 09:38:39.038159+01	2025-02-18 11:48:48.608304+01	book	f	210	\N	\N	\N	\N	none	f	0	\N	b0000000-0000-4000-8000-000000000038	2025-02-08 11:08:38.955627+01
39	Łaskawe	Jonathan Littell	Novel	1043	2025-07-02	\N	\N	reading	\N	\N	\N	\N	English	\N	2023-02-09 09:39:40.04826+01	2025-03-27 12:26:25.982041+01	book	f	160	\N	\N	\N	\N	none	f	0	\N	b0000000-0000-4000-8000-000000000039	2025-02-09 11:09:39.965728+01
40	Ćwiczenia stylistyczne	Raymond Queneau	Novel	204	2025-09-01	\N	\N	reading	\N	\N	\N	\N	English	\N	2023-02-10 09:40:41.058361+01	2025-01-26 11:25:25.375981+01	book	f	20	\N	\N	\N	\N	none	f	0	\N	b0000000-0000-4000-8000-000000000040	2025-02-10 11:10:40.975829+01
1	The Fellowship of the Ring	J.R.R. Tolkien	Fantasy	423	2022-12-10	2023-01-01	6	read	\N	\N	\N	\N	English	\N	2023-01-02 09:01:01.664422+01	2025-02-07 11:37:37.497193+01	book	f	423	The Lord of the Rings	\N	\N	\N	none	f	3	\N	b0000000-0000-4000-8000-000000000001	2025-01-02 10:31:01.58189+01
2	The Two Towers	J.R.R. Tolkien	Fantasy	352	2023-01-05	2023-02-14	5	read	\N	\N	\N	\N	English	file:///tmp/covers/my%20cover.jpg	2023-01-03 09:02:02.674523+01	2025-03-16 12:15:14.87093+01	book	f	352	The Lord of the Rings	\N	\N	\N	none	f	1	abababababababababababababababababababababababababababababababab	b0000000-0000-4000-8000-000000000002	2025-01-03 10:32:02.591991+01
4	Solaris	Stanisław Lem	Science Fiction	204	2023-05-01	2023-05-10	4	read		\N	\N	\N	English	\N	2023-01-05 09:04:04.694725+01	2025-02-21 11:51:51.638607+01	book	f	204	\N	\N	\N	\\N	audiobook	f	1	\N	b0000000-0000-4000-8000-000000000004	2025-01-05 10:34:04.612193+01
35	The Odyssey	Homer	\N	541	\N	\N	\N	planned	\N	\N	\N	\N	\N	\N	2023-02-05 09:35:36.007856+01	2025-02-04 11:34:34.46689+01	\N	\N	\N	\N	\N	\N	\N	\N	\N	0	\N	b0000000-0000-4000-8000-000000000035	2025-02-05 11:05:35.925324+01
36	Ulysses xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx📚	James Joyce xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx📚	Modernism xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx📚	99999	\N	\N	6	planned	\N	978-xxxxxxxxxxxxxxx📚	Shakespeare and Company xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx📚	32767	English xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx📚	/tmp/covers/cccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccc.jpg	2023-02-06 09:36:37.017957+01	2025-03-13 12:12:11.840627+01	book	t	99999	Dublin xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx📚	1922-02-02	Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long Long 	\N	none	t	0	\N	b0000000-0000-4000-8000-000000000036	2025-02-06 11:06:36.935425+01
37	Gödel, Escher, Bach: "an Eternal Golden Braid"	Douglas R. Hofstadter	Mathematics, Philosophy	777	2025-03-01	\N	\N	reading	Tab\there\nSecond line\r\nA backslash \\ and a typed \\t \\n \\N\n"Double" and 'single' quotes, emoji 📚, Zażółć gęślą jaźń\n\\.\n\n  trailing spaces  	978-0-465-02656-2	Basic Books	1979	Polski	/tmp/covers/1.jpg	2023-02-07 09:37:38.028058+01	2025-01-12 11:11:11.234567+01	book	t	120	\N	1979-02-05	\\N	Controls \b \f \v and a path C:\\new\\table\nCOPY public.books FROM stdin;	none	t	0	0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef	b0000000-0000-4000-8000-000000000037	2025-02-07 11:07:37.945526+01
\.


--
-- Data for Name: challenges; Type: TABLE DATA; Schema: public; Owner: -
--

COPY public.challenges (id, name, target_books, deadline, created_at, metric, target_value, period_unit, period_count, uuid, updated_at, client_updated_at) FROM stdin;
1	Zima z Tolkienem	4	2023-03-31	2023-01-01 13:00:00.123456+01	books	4	months	3	c0000000-0000-4000-8000-000000000001	2025-02-07 11:37:37.497193+01	2025-01-02 10:31:01.58189+01
2	Five hundred pages	500	2024-02-29	2024-01-01 13:00:00+01	pages	500	custom	0	c0000000-0000-4000-8000-000000000002	2025-03-16 12:15:14.87093+01	2025-01-03 10:32:02.591991+01
3	Twenty a day	20	2024-02-04	2024-01-29 07:15:30.5+01	pages_per_day	20	days	7	c0000000-0000-4000-8000-000000000003	2025-01-15 11:14:14.26487+01	2025-01-03 13:00:00.5+01
4	A book a week	52	2025-12-25	2024-12-26 19:45:12.000789+01	books	52	years	1	c0000000-0000-4000-8000-000000000004	2025-02-21 11:51:51.638607+01	2025-01-05 10:34:04.612193+01
\.


--
-- Data for Name: favorite_quotes; Type: TABLE DATA; Schema: public; Owner: -
--

COPY public.favorite_quotes (id, book_id, quote, page, uuid, updated_at, client_updated_at) FROM stdin;
1	37	Tab\there\nSecond line\r\nA backslash \\ and a typed \\t \\n \\N\n"Double" and 'single' quotes, emoji 📚, Zażółć gęślą jaźń\n\\.\n\n  trailing spaces  	7	f0000000-0000-4000-8000-000000000001	2025-02-07 11:37:37.497193+01	2025-01-02 10:31:01.58189+01
2	37	\\N	\N	f0000000-0000-4000-8000-000000000002	2025-03-16 12:15:14.87093+01	2025-01-03 10:32:02.591991+01
4	1	Not all those who wander are lost.	\N	f0000000-0000-4000-8000-000000000004	2025-02-21 11:51:51.638607+01	2025-01-05 10:34:04.612193+01
5	7	It is a truth universally acknowledged	1	f0000000-0000-4000-8000-000000000005	2025-03-30 13:29:29.012344+02	2025-01-06 10:35:05.622294+01
6	9	Big Brother is watching you	3	f0000000-0000-4000-8000-000000000006	2025-01-29 11:28:28.406284+01	2025-01-07 10:36:06.632395+01
3	37	\\.	12	f0000000-0000-4000-8000-000000000003	2025-01-15 11:14:14.26487+01	2025-01-03 13:00:00.5+01
\.


--
-- Data for Name: highlights; Type: TABLE DATA; Schema: public; Owner: -
--

COPY public.highlights (id, book_id, title, page, note, created_at, uuid, updated_at, client_updated_at) FROM stdin;
1	37	Without a page	\N	\N	2023-01-02 09:01:01.664422+01	d0000000-0000-4000-8000-000000000001	2025-02-07 11:37:37.497193+01	2025-01-02 10:31:01.58189+01
2	37	Later page	300	Tab\there\nSecond line\r\nA backslash \\ and a typed \\t \\n \\N\n"Double" and 'single' quotes, emoji 📚, Zażółć gęślą jaźń\n\\.\n\n  trailing spaces  	2023-01-03 09:02:02.674523+01	d0000000-0000-4000-8000-000000000002	2025-03-16 12:15:14.87093+01	2025-01-03 10:32:02.591991+01
4	37	Same page, second	20	a\tb	2023-01-05 09:04:04.694725+01	d0000000-0000-4000-8000-000000000004	2025-02-21 11:51:51.638607+01	2025-01-05 10:34:04.612193+01
5	37	Also without a page	\N	note	2023-01-06 09:05:05.704826+01	d0000000-0000-4000-8000-000000000005	2025-03-30 13:29:29.012344+02	2025-01-06 10:35:05.622294+01
6	6	Litany against fear	8	Fear is the mind-killer	2023-01-07 09:06:06.714927+01	d0000000-0000-4000-8000-000000000006	2025-01-29 11:28:28.406284+01	2025-01-07 10:36:06.632395+01
3	37	Same page, first	20	\\N	2023-01-04 09:03:03.684624+01	d0000000-0000-4000-8000-000000000003	2025-01-15 11:14:14.26487+01	2025-01-03 13:00:00.5+01
\.


--
-- Data for Name: reading_sessions; Type: TABLE DATA; Schema: public; Owner: -
--

COPY public.reading_sessions (id, book_id, session_date, page_start, page_end, source, created_at, uuid, updated_at, client_updated_at) FROM stdin;
1	31	2024-01-29	0	40	manual	2023-01-02 09:01:01.664422+01	e0000000-0000-4000-8000-000000000001	2025-02-07 11:37:37.497193+01	2025-01-02 10:31:01.58189+01
2	31	2024-01-30	40	95	manual	2023-01-03 09:02:02.674523+01	e0000000-0000-4000-8000-000000000002	2025-03-16 12:15:14.87093+01	2025-01-03 10:32:02.591991+01
4	31	2024-02-01	120	180	manual	2023-01-05 09:04:04.694725+01	e0000000-0000-4000-8000-000000000004	2025-02-21 11:51:51.638607+01	2025-01-05 10:34:04.612193+01
5	31	2024-02-02	180	300	manual	2023-01-06 09:05:05.704826+01	e0000000-0000-4000-8000-000000000005	2025-03-30 13:29:29.012344+02	2025-01-06 10:35:05.622294+01
6	4	2023-05-10	150	180	manual	2023-01-07 09:06:06.714927+01	e0000000-0000-4000-8000-000000000006	2025-01-29 11:28:28.406284+01	2025-01-07 10:36:06.632395+01
7	4	2023-05-10	180	204	completion	2023-01-08 09:07:07.725028+01	e0000000-0000-4000-8000-000000000007	2025-03-07 12:06:05.780021+01	2025-01-08 10:37:07.642496+01
8	4	2023-05-07	0	150	manual	2023-01-09 09:08:08.735129+01	e0000000-0000-4000-8000-000000000008	2025-01-06 11:05:05.173961+01	2025-01-09 10:38:08.652597+01
9	6	2023-12-30	200	300	manual	2023-01-10 09:09:09.74523+01	e0000000-0000-4000-8000-000000000009	2025-02-12 11:42:42.547698+01	2025-01-10 10:39:09.662698+01
10	6	2023-12-31	300	414	completion	2023-01-11 09:10:10.755331+01	e0000000-0000-4000-8000-000000000010	2025-03-21 12:20:19.921435+01	2025-01-11 10:40:10.672799+01
11	7	2024-01-01	0	60	manual	2023-01-12 09:11:11.765432+01	e0000000-0000-4000-8000-000000000011	2025-01-20 11:19:19.315375+01	2025-01-12 10:41:11.6829+01
12	8	2023-12-31	0	25	manual	2023-01-13 09:12:12.775533+01	e0000000-0000-4000-8000-000000000012	2025-02-26 11:56:56.689112+01	2025-01-13 10:42:12.693001+01
13	37	2025-03-01	0	45	manual	2023-01-14 09:13:13.785634+01	e0000000-0000-4000-8000-000000000013	2025-04-04 13:34:34.062849+02	2025-01-14 10:43:13.703102+01
14	37	2025-03-04	45	120	manual	2023-01-15 09:14:14.795735+01	e0000000-0000-4000-8000-000000000014	2025-02-03 11:33:33.456789+01	2025-01-15 10:44:14.713203+01
15	37	2025-03-09	120	133	manual	2023-01-16 09:15:15.805836+01	e0000000-0000-4000-8000-000000000015	2025-03-12 12:11:10.830526+01	2025-01-16 10:45:15.723304+01
16	13	2025-03-03	0	296	completion	2023-01-17 09:16:16.815937+01	e0000000-0000-4000-8000-000000000016	2025-01-11 11:10:10.224466+01	2025-01-17 10:46:16.733405+01
17	13	2025-03-01	0	100	manual	2023-01-18 09:17:17.826038+01	e0000000-0000-4000-8000-000000000017	2025-02-17 11:47:47.598203+01	2025-01-18 10:47:17.743506+01
18	35	2025-04-02	0	33	manual	2023-01-19 09:18:18.836139+01	e0000000-0000-4000-8000-000000000018	2025-03-26 12:25:24.97194+01	2025-01-19 10:48:18.753607+01
19	25	2025-04-03	0	21	manual	2023-01-20 09:19:19.84624+01	e0000000-0000-4000-8000-000000000019	2025-01-25 11:24:24.36588+01	2025-01-20 10:49:19.763708+01
22	38	2025-07-02	0	20	manual	2023-01-23 09:22:22.876543+01	e0000000-0000-4000-8000-000000000022	2025-02-08 11:38:38.507294+01	2025-01-23 10:52:22.794011+01
23	39	2025-07-05	0	10	manual	2023-01-24 09:23:23.886644+01	e0000000-0000-4000-8000-000000000023	2025-03-17 12:16:15.881031+01	2025-01-24 10:53:23.804112+01
24	38	2025-07-08	25	46	manual	2023-01-25 09:24:24.896745+01	e0000000-0000-4000-8000-000000000024	2025-01-16 11:15:15.274971+01	2025-01-25 10:54:24.814213+01
25	39	2025-07-11	20	31	manual	2023-01-26 09:25:25.906846+01	e0000000-0000-4000-8000-000000000025	2025-02-22 11:52:52.648708+01	2025-01-26 10:55:25.824314+01
26	38	2025-07-14	50	72	manual	2023-01-27 09:26:26.916947+01	e0000000-0000-4000-8000-000000000026	2025-03-31 13:30:30.022445+02	2025-01-27 10:56:26.834415+01
27	39	2025-07-17	40	52	manual	2023-01-28 09:27:27.927048+01	e0000000-0000-4000-8000-000000000027	2025-01-30 11:29:29.416385+01	2025-01-28 10:57:27.844516+01
28	38	2025-07-20	75	98	manual	2023-01-29 09:28:28.937149+01	e0000000-0000-4000-8000-000000000028	2025-03-08 12:07:06.790122+01	2025-01-29 10:58:28.854617+01
29	39	2025-07-23	60	73	manual	2023-01-30 09:29:29.94725+01	e0000000-0000-4000-8000-000000000029	2025-01-07 11:06:06.184062+01	2025-01-30 10:59:29.864718+01
30	38	2025-07-26	100	124	manual	2023-01-31 09:30:30.957351+01	e0000000-0000-4000-8000-000000000030	2025-02-13 11:43:43.557799+01	2025-01-31 11:00:30.874819+01
31	39	2025-07-29	80	94	manual	2023-02-01 09:31:31.967452+01	e0000000-0000-4000-8000-000000000031	2025-03-22 12:21:20.931536+01	2025-02-01 11:01:31.88492+01
32	38	2025-08-01	125	150	manual	2023-02-02 09:32:32.977553+01	e0000000-0000-4000-8000-000000000032	2025-01-21 11:20:20.325476+01	2025-02-02 11:02:32.895021+01
33	39	2025-08-04	100	115	manual	2023-02-03 09:33:33.987654+01	e0000000-0000-4000-8000-000000000033	2025-02-27 11:57:57.699213+01	2025-02-03 11:03:33.905122+01
34	38	2025-08-07	150	176	manual	2023-02-04 09:34:34.997755+01	e0000000-0000-4000-8000-000000000034	2025-04-05 13:35:35.07295+02	2025-02-04 11:04:34.915223+01
35	39	2025-08-10	120	136	manual	2023-02-05 09:35:36.007856+01	e0000000-0000-4000-8000-000000000035	2025-02-04 11:34:34.46689+01	2025-02-05 11:05:35.925324+01
36	38	2025-08-13	175	202	manual	2023-02-06 09:36:37.017957+01	e0000000-0000-4000-8000-000000000036	2025-03-13 12:12:11.840627+01	2025-02-06 11:06:36.935425+01
37	39	2025-08-16	140	157	manual	2023-02-07 09:37:38.028058+01	e0000000-0000-4000-8000-000000000037	2025-01-12 11:11:11.234567+01	2025-02-07 11:07:37.945526+01
3	31	2024-01-31	95	120	manual	2023-01-04 09:03:03.684624+01	e0000000-0000-4000-8000-000000000003	2025-01-15 11:14:14.26487+01	2025-01-03 13:00:00.5+01
\.


--
-- Data for Name: sync_tombstones; Type: TABLE DATA; Schema: public; Owner: -
--

COPY public.sync_tombstones (id, entity, uuid, deleted_at) FROM stdin;
1	books	b0000000-0000-4000-8000-000000000041	2025-12-01 21:01:00.987654+01
2	tags	a0000000-0000-4000-8000-000000000004	2025-12-01 21:02:00.987654+01
3	favorite_quotes	f0000000-0000-4000-8000-000000000007	2025-12-01 21:03:00.987654+01
4	highlights	d0000000-0000-4000-8000-000000000007	2025-12-01 21:04:00.987654+01
5	challenges	c0000000-0000-4000-8000-000000000005	2025-12-01 21:05:00.987654+01
6	reading_sessions	e0000000-0000-4000-8000-000000000021	2025-12-01 21:06:00.987654+01
\.


--
-- Data for Name: tags; Type: TABLE DATA; Schema: public; Owner: -
--

COPY public.tags (id, name, color, uuid, updated_at, client_updated_at) FROM stdin;
1	favourite	#e91e63	a0000000-0000-4000-8000-000000000001	2025-02-07 11:37:37.497193+01	2025-01-02 10:31:01.58189+01
2	pożyczone	#3f51b5	a0000000-0000-4000-8000-000000000002	2025-03-16 12:15:14.87093+01	2025-01-03 10:32:02.591991+01
5	dom	#795548	a0000000-0000-4000-8000-000000000005	2025-03-30 13:29:29.012344+02	2025-01-06 10:35:05.622294+01
6	Łódź	#607d8b	a0000000-0000-4000-8000-000000000006	2025-01-29 11:28:28.406284+01	2025-01-07 10:36:06.632395+01
7	Zoo	#ff9800	a0000000-0000-4000-8000-000000000007	2025-03-07 12:06:05.780021+01	2025-01-08 10:37:07.642496+01
8	ćwiczenia	#8bc34a	a0000000-0000-4000-8000-000000000008	2025-01-06 11:05:05.173961+01	2025-01-09 10:38:08.652597+01
3	to reread	#009688	a0000000-0000-4000-8000-000000000003	2025-01-15 11:14:14.26487+01	2025-01-03 13:00:00.5+01
\.


--
-- Name: book_loans_id_seq; Type: SEQUENCE SET; Schema: public; Owner: -
--

SELECT pg_catalog.setval('public.book_loans_id_seq', 7, true);


--
-- Name: books_id_seq; Type: SEQUENCE SET; Schema: public; Owner: -
--

SELECT pg_catalog.setval('public.books_id_seq', 41, true);


--
-- Name: challenges_id_seq; Type: SEQUENCE SET; Schema: public; Owner: -
--

SELECT pg_catalog.setval('public.challenges_id_seq', 5, true);


--
-- Name: favorite_quotes_id_seq; Type: SEQUENCE SET; Schema: public; Owner: -
--

SELECT pg_catalog.setval('public.favorite_quotes_id_seq', 7, true);


--
-- Name: highlights_id_seq; Type: SEQUENCE SET; Schema: public; Owner: -
--

SELECT pg_catalog.setval('public.highlights_id_seq', 7, true);


--
-- Name: reading_sessions_id_seq; Type: SEQUENCE SET; Schema: public; Owner: -
--

SELECT pg_catalog.setval('public.reading_sessions_id_seq', 37, true);


--
-- Name: sync_tombstones_id_seq; Type: SEQUENCE SET; Schema: public; Owner: -
--

SELECT pg_catalog.setval('public.sync_tombstones_id_seq', 6, true);


--
-- Name: tags_id_seq; Type: SEQUENCE SET; Schema: public; Owner: -
--

SELECT pg_catalog.setval('public.tags_id_seq', 19, true);


--
-- Name: achievements_unlocked achievements_unlocked_pkey; Type: CONSTRAINT; Schema: public; Owner: -
--

ALTER TABLE ONLY public.achievements_unlocked
    ADD CONSTRAINT achievements_unlocked_pkey PRIMARY KEY (key);


--
-- Name: book_loans book_loans_pkey; Type: CONSTRAINT; Schema: public; Owner: -
--

ALTER TABLE ONLY public.book_loans
    ADD CONSTRAINT book_loans_pkey PRIMARY KEY (id);


--
-- Name: book_tags book_tags_pkey; Type: CONSTRAINT; Schema: public; Owner: -
--

ALTER TABLE ONLY public.book_tags
    ADD CONSTRAINT book_tags_pkey PRIMARY KEY (book_id, tag_id);


--
-- Name: books books_pkey; Type: CONSTRAINT; Schema: public; Owner: -
--

ALTER TABLE ONLY public.books
    ADD CONSTRAINT books_pkey PRIMARY KEY (id);


--
-- Name: books books_uuid_key; Type: CONSTRAINT; Schema: public; Owner: -
--

ALTER TABLE ONLY public.books
    ADD CONSTRAINT books_uuid_key UNIQUE (uuid);


--
-- Name: challenges challenges_pkey; Type: CONSTRAINT; Schema: public; Owner: -
--

ALTER TABLE ONLY public.challenges
    ADD CONSTRAINT challenges_pkey PRIMARY KEY (id);


--
-- Name: challenges challenges_uuid_key; Type: CONSTRAINT; Schema: public; Owner: -
--

ALTER TABLE ONLY public.challenges
    ADD CONSTRAINT challenges_uuid_key UNIQUE (uuid);


--
-- Name: favorite_quotes favorite_quotes_pkey; Type: CONSTRAINT; Schema: public; Owner: -
--

ALTER TABLE ONLY public.favorite_quotes
    ADD CONSTRAINT favorite_quotes_pkey PRIMARY KEY (id);


--
-- Name: favorite_quotes favorite_quotes_uuid_key; Type: CONSTRAINT; Schema: public; Owner: -
--

ALTER TABLE ONLY public.favorite_quotes
    ADD CONSTRAINT favorite_quotes_uuid_key UNIQUE (uuid);


--
-- Name: highlights highlights_pkey; Type: CONSTRAINT; Schema: public; Owner: -
--

ALTER TABLE ONLY public.highlights
    ADD CONSTRAINT highlights_pkey PRIMARY KEY (id);


--
-- Name: highlights highlights_uuid_key; Type: CONSTRAINT; Schema: public; Owner: -
--

ALTER TABLE ONLY public.highlights
    ADD CONSTRAINT highlights_uuid_key UNIQUE (uuid);


--
-- Name: reading_sessions reading_sessions_book_id_session_date_source_key; Type: CONSTRAINT; Schema: public; Owner: -
--

ALTER TABLE ONLY public.reading_sessions
    ADD CONSTRAINT reading_sessions_book_id_session_date_source_key UNIQUE (book_id, session_date, source);


--
-- Name: reading_sessions reading_sessions_pkey; Type: CONSTRAINT; Schema: public; Owner: -
--

ALTER TABLE ONLY public.reading_sessions
    ADD CONSTRAINT reading_sessions_pkey PRIMARY KEY (id);


--
-- Name: reading_sessions reading_sessions_uuid_key; Type: CONSTRAINT; Schema: public; Owner: -
--

ALTER TABLE ONLY public.reading_sessions
    ADD CONSTRAINT reading_sessions_uuid_key UNIQUE (uuid);


--
-- Name: sync_tombstones sync_tombstones_entity_uuid_key; Type: CONSTRAINT; Schema: public; Owner: -
--

ALTER TABLE ONLY public.sync_tombstones
    ADD CONSTRAINT sync_tombstones_entity_uuid_key UNIQUE (entity, uuid);


--
-- Name: sync_tombstones sync_tombstones_pkey; Type: CONSTRAINT; Schema: public; Owner: -
--

ALTER TABLE ONLY public.sync_tombstones
    ADD CONSTRAINT sync_tombstones_pkey PRIMARY KEY (id);


--
-- Name: tags tags_name_key; Type: CONSTRAINT; Schema: public; Owner: -
--

ALTER TABLE ONLY public.tags
    ADD CONSTRAINT tags_name_key UNIQUE (name);


--
-- Name: tags tags_pkey; Type: CONSTRAINT; Schema: public; Owner: -
--

ALTER TABLE ONLY public.tags
    ADD CONSTRAINT tags_pkey PRIMARY KEY (id);


--
-- Name: tags tags_uuid_key; Type: CONSTRAINT; Schema: public; Owner: -
--

ALTER TABLE ONLY public.tags
    ADD CONSTRAINT tags_uuid_key UNIQUE (uuid);


--
-- Name: idx_book_loans_book; Type: INDEX; Schema: public; Owner: -
--

CREATE INDEX idx_book_loans_book ON public.book_loans USING btree (book_id);


--
-- Name: idx_book_loans_open; Type: INDEX; Schema: public; Owner: -
--

CREATE UNIQUE INDEX idx_book_loans_open ON public.book_loans USING btree (book_id) WHERE (returned_on IS NULL);


--
-- Name: idx_book_tags_book_id; Type: INDEX; Schema: public; Owner: -
--

CREATE INDEX idx_book_tags_book_id ON public.book_tags USING btree (book_id);


--
-- Name: idx_books_end_date; Type: INDEX; Schema: public; Owner: -
--

CREATE INDEX idx_books_end_date ON public.books USING btree (end_date);


--
-- Name: idx_books_genre; Type: INDEX; Schema: public; Owner: -
--

CREATE INDEX idx_books_genre ON public.books USING btree (genre);


--
-- Name: idx_books_status; Type: INDEX; Schema: public; Owner: -
--

CREATE INDEX idx_books_status ON public.books USING btree (status);


--
-- Name: idx_books_sync; Type: INDEX; Schema: public; Owner: -
--

CREATE INDEX idx_books_sync ON public.books USING btree (updated_at);


--
-- Name: idx_challenges_deadline; Type: INDEX; Schema: public; Owner: -
--

CREATE INDEX idx_challenges_deadline ON public.challenges USING btree (deadline);


--
-- Name: idx_challenges_sync; Type: INDEX; Schema: public; Owner: -
--

CREATE INDEX idx_challenges_sync ON public.challenges USING btree (updated_at);


--
-- Name: idx_favorite_quotes_book_id; Type: INDEX; Schema: public; Owner: -
--

CREATE INDEX idx_favorite_quotes_book_id ON public.favorite_quotes USING btree (book_id);


--
-- Name: idx_favorite_quotes_sync; Type: INDEX; Schema: public; Owner: -
--

CREATE INDEX idx_favorite_quotes_sync ON public.favorite_quotes USING btree (updated_at);


--
-- Name: idx_highlights_book_id; Type: INDEX; Schema: public; Owner: -
--

CREATE INDEX idx_highlights_book_id ON public.highlights USING btree (book_id);


--
-- Name: idx_highlights_sync; Type: INDEX; Schema: public; Owner: -
--

CREATE INDEX idx_highlights_sync ON public.highlights USING btree (updated_at);


--
-- Name: idx_reading_sessions_book_id; Type: INDEX; Schema: public; Owner: -
--

CREATE INDEX idx_reading_sessions_book_id ON public.reading_sessions USING btree (book_id);


--
-- Name: idx_reading_sessions_date; Type: INDEX; Schema: public; Owner: -
--

CREATE INDEX idx_reading_sessions_date ON public.reading_sessions USING btree (session_date);


--
-- Name: idx_reading_sessions_sync; Type: INDEX; Schema: public; Owner: -
--

CREATE INDEX idx_reading_sessions_sync ON public.reading_sessions USING btree (updated_at);


--
-- Name: idx_tags_sync; Type: INDEX; Schema: public; Owner: -
--

CREATE INDEX idx_tags_sync ON public.tags USING btree (updated_at);


--
-- Name: books books_touch_updated_at; Type: TRIGGER; Schema: public; Owner: -
--

CREATE TRIGGER books_touch_updated_at BEFORE UPDATE ON public.books FOR EACH ROW EXECUTE FUNCTION public.touch_updated_at();


--
-- Name: challenges challenges_touch_updated_at; Type: TRIGGER; Schema: public; Owner: -
--

CREATE TRIGGER challenges_touch_updated_at BEFORE UPDATE ON public.challenges FOR EACH ROW EXECUTE FUNCTION public.touch_updated_at();


--
-- Name: favorite_quotes favorite_quotes_touch_updated_at; Type: TRIGGER; Schema: public; Owner: -
--

CREATE TRIGGER favorite_quotes_touch_updated_at BEFORE UPDATE ON public.favorite_quotes FOR EACH ROW EXECUTE FUNCTION public.touch_updated_at();


--
-- Name: highlights highlights_touch_updated_at; Type: TRIGGER; Schema: public; Owner: -
--

CREATE TRIGGER highlights_touch_updated_at BEFORE UPDATE ON public.highlights FOR EACH ROW EXECUTE FUNCTION public.touch_updated_at();


--
-- Name: reading_sessions reading_sessions_touch_updated_at; Type: TRIGGER; Schema: public; Owner: -
--

CREATE TRIGGER reading_sessions_touch_updated_at BEFORE UPDATE ON public.reading_sessions FOR EACH ROW EXECUTE FUNCTION public.touch_updated_at();


--
-- Name: tags tags_touch_updated_at; Type: TRIGGER; Schema: public; Owner: -
--

CREATE TRIGGER tags_touch_updated_at BEFORE UPDATE ON public.tags FOR EACH ROW EXECUTE FUNCTION public.touch_updated_at();


--
-- Name: book_loans book_loans_book_id_fkey; Type: FK CONSTRAINT; Schema: public; Owner: -
--

ALTER TABLE ONLY public.book_loans
    ADD CONSTRAINT book_loans_book_id_fkey FOREIGN KEY (book_id) REFERENCES public.books(id) ON DELETE CASCADE;


--
-- Name: book_tags book_tags_book_id_fkey; Type: FK CONSTRAINT; Schema: public; Owner: -
--

ALTER TABLE ONLY public.book_tags
    ADD CONSTRAINT book_tags_book_id_fkey FOREIGN KEY (book_id) REFERENCES public.books(id) ON DELETE CASCADE;


--
-- Name: book_tags book_tags_tag_id_fkey; Type: FK CONSTRAINT; Schema: public; Owner: -
--

ALTER TABLE ONLY public.book_tags
    ADD CONSTRAINT book_tags_tag_id_fkey FOREIGN KEY (tag_id) REFERENCES public.tags(id) ON DELETE CASCADE;


--
-- Name: favorite_quotes favorite_quotes_book_id_fkey; Type: FK CONSTRAINT; Schema: public; Owner: -
--

ALTER TABLE ONLY public.favorite_quotes
    ADD CONSTRAINT favorite_quotes_book_id_fkey FOREIGN KEY (book_id) REFERENCES public.books(id) ON DELETE CASCADE;


--
-- Name: highlights highlights_book_id_fkey; Type: FK CONSTRAINT; Schema: public; Owner: -
--

ALTER TABLE ONLY public.highlights
    ADD CONSTRAINT highlights_book_id_fkey FOREIGN KEY (book_id) REFERENCES public.books(id) ON DELETE CASCADE;


--
-- Name: reading_sessions reading_sessions_book_id_fkey; Type: FK CONSTRAINT; Schema: public; Owner: -
--

ALTER TABLE ONLY public.reading_sessions
    ADD CONSTRAINT reading_sessions_book_id_fkey FOREIGN KEY (book_id) REFERENCES public.books(id) ON DELETE CASCADE;


--
-- PostgreSQL database dump complete
--

\unrestrict VfNdjEfxOYbxgbnWzrHxh2euWbTXOvoUbBoHNhCmJQ3zNMiySZRDgeav2srzRda

